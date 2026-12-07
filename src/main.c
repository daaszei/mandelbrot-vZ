/**
 * @file main.c
 * @brief Main entry point for the mandelbrot application.
 * @author K. Desnos
 * @date 2026.09.15
 */

#include <stdio.h>
#include <stdlib.h>

#include "md5.h"
#include "clock.h"
#include "yuvDisplay.h"
#include "mandelbrot.h"
#include "trace.h"

#include <omp.h>

#define MAX_ITER 75

int stopThreads = 0;

// structure contenant les bornes du plan complexe pour chaque frame
// ce que va recevoir la fonction fillMandelbrot, on fait ca pour les retenir avant on les oubliait a chaque fois
typedef struct{
    double xMin, xMax, yMin, yMax;
} Frame;

// structure contenant les points de la trajectoire
typedef struct{
    unsigned int originIndex, destinationIndex, step;
} TrajectoryState; // position dans la trajectoire 

// calcule la fenetre de l'image courante puis avance à l'image d'après 
// retourne 1 si cette image est la dernière image du segment, 0 sinon
static int nextFrame(TrajectoryState *s, Frame *f){

    TrajectoryPoint *origin = &trajectory[s->originIndex]; // point de départ de la trajectoire
    TrajectoryPoint *destination = &trajectory[s->destinationIndex]; // point d'arrivée de la trajectoire

    double ratio = (double)s->step / (double)destination->steps; // ratio de progression entre les deux points de la trajectoire

    complex double center = (destination->center - origin->center) * ratio + origin->center; // centre de l'image courante
    double delta = (destination->length - origin->length) * ratio + origin->length; // taille de l'image courante

    // on trouve les bornes
    f->xMin = creal(center) - delta / 2; // bord gauche
    f->xMax = creal(center) + delta / 2; // bord droit
    f->yMin = cimag(center) - delta / 2; // bord bas    
    f->yMax = cimag(center) + delta / 2; // bord haut

     // Avance de la trajectoire pour le prochain appel 
    int endOfSegment = 0;

    // On passe a l'image suivante. Si on a atteint le nombre d'images du
    // segment, on a fini ce segment.
    if (++s->step >= destination->steps)
    {
        s->step = 0; // on repart de la premiere image du segment suivant

        // On decale les deux waypoints d'un cran. Le modulo fait revenir
        // a 0 apres le dernier point : la trajectoire boucle indefiniment.
        s->originIndex = (s->originIndex + 1) % trajectoryLength;
        s->destinationIndex = (s->destinationIndex + 1) % trajectoryLength;

        endOfSegment = 1; // pour afficher le fps à la fin du segment
    }
    return endOfSegment;


}


// on doit calculer les lignes, chaque thread prend la ligne suivante via cnt partagé 
// sinon si on fait pas ca et que on laisse parallel for, master ne peut pas faire md5 pendant que les autres threads calculent 
// donc au lieu d'ouvrir le parallel dans fill on le fait dans le main et chaque thread va chercher sa ligne avec un cnt partagé
static void fillRows(unsigned int *set, unsigned int width, unsigned int height, Frame *frame, unsigned int maxIter, int *nextRow){
     
    double dy=(frame->yMax - frame->yMin)/(height-1);
    double dx=(frame->xMax - frame->xMin)/(width-1);

    while(1){
        int j;
        // on veut que un seul ligne à la fois rentre dans le conteur pour avoir son index 
        // si on fait pas ca alors plusieurs threads peuvent lire la meme valeur avant que le compteur soit incrémenter donc vont faire la même ligne plusieurs fois
        #pragma omp atomic capture
        j = (*nextRow)++;

        if (j >= (int)height) break; // si plus de ligne alors on sort 

        double y = frame->yMin + dy * j;
        for (unsigned int i = 0; i < width; i++)
        {
            double x = frame->xMin + dx * i;
            set[j * width + i] = mandelbrot(x, y, maxIter);
        
        }

}
}

int main(int argc, char *argv[])
{

    // Set the number of threads for OpenMP
    int nthreads = (argc > 1) ? atoi(argv[1]) : 8;
    if (nthreads < 1) nthreads = 1;
    omp_set_dynamic(0);
    omp_set_num_threads(nthreads);

    // Initialize display
    yuvDisplayInit(0, DISPLAY_W, DISPLAY_H);
    initYUVLut(MAX_ITER);   
    
    // Allocation unique avant la boucle temps réel
    // on crée deux buffers : un contient image courante (N) et l'autre image suivante (N+1) 

    unsigned int *mandelbrot_set[2];
    mandelbrot_set[0] = (unsigned int *)malloc(DISPLAY_H * DISPLAY_W * sizeof(unsigned int));
    mandelbrot_set[1] = (unsigned int *)malloc(DISPLAY_H * DISPLAY_W * sizeof(unsigned int));

    unsigned char *yuv_image = (unsigned char *)malloc(DISPLAY_H * DISPLAY_W * 3 * sizeof(unsigned char));
    if (mandelbrot_set[0] == NULL || mandelbrot_set[1] == NULL || yuv_image == NULL) {
        fprintf(stderr, "Memory allocation failed\n");
        return -1;
    }

    // Cumulative time and steps
    double cumulativeTime = 0;
    unsigned int cumulativeSteps = 0;
    unsigned int step = 0; // images affichées depuis le dernier affichage du fps

    // Trajectory state
    TrajectoryState trajectoryState = {0, 1, 0}; // segment de trajectoire initial de 0 à 1, image 0
    Frame currentFrame, followingFrame;

    // on fait d'abord la première image avant la boucle car sinon on a un affichage vide au début
    int currentEndofSegment = nextFrame(&trajectoryState, &currentFrame);
    {
    int row=0;
    #pragma omp parallel shared(row)
    {
        fillRows(mandelbrot_set[0], DISPLAY_W, DISPLAY_H, &currentFrame, MAX_ITER, &row);
    }
}
    int current =0; // index du buffer qui a l'image current 

    startTiming(0);

    while (!stopThreads)
    {

        // on fait l'image suivante (N+1)

        // on commence par calculer les paramètres de N+1
        int followingEndOfSegment=nextFrame(&trajectoryState, &followingFrame);

        int row=0;
        #pragma omp parallel shared(row)
        {
            #pragma omp master
            {
                // YUV MD5 Display
                // Compute MD5
                TRACE_CALL_VOID(MD5_Update, DISPLAY_H * DISPLAY_W * sizeof(unsigned int), mandelbrot_set[current]);
                
                // Display mandelbrot

                mandelbrotToYUV(yuv_image, mandelbrot_set[current], DISPLAY_H, DISPLAY_W, MAX_ITER);

                TRACE_CALL_VOID(yuvDisplay, 0, yuv_image, yuv_image + DISPLAY_H * DISPLAY_W, yuv_image + (unsigned int)(1.5 * DISPLAY_H * DISPLAY_W));

            }
            // les autres threads font le calcul de l'image suivante
            // quand master a fini donc vient faire aussi
            fillRows(mandelbrot_set[1-current], DISPLAY_W, DISPLAY_H, &followingFrame, MAX_ITER, &row);
        }

        // image N+1 complète, on peut l'afficher à la prochaine itération donc on change de buffer
       

        step++;

        if (currentEndofSegment) // on affiche quand à la fin du segment de l'image current 
        {
            // Display clock
            unsigned int time = stopTiming(0);
            double elapsedSeconds = time / 1000000.0;
            cumulativeTime += elapsedSeconds;
            cumulativeSteps += step;
            double fps = step / elapsedSeconds;
            double cumulativeFps = cumulativeSteps / cumulativeTime;
            printf("FPS: %.2f (global: %.2f)\n", fps, cumulativeFps);

            step=0; //reset frames for next segment
            startTiming(0);

        }

        current=1-current; // on change de buffer pour la prochaine itération
        currentEndofSegment=followingEndOfSegment; // on met à jour le flag de fin de segment pour la prochaine itération

    }

    // Finalize display
    yuvFinalize(0);

    // Free allocated memory
    free(mandelbrot_set[0]);
    free(mandelbrot_set[1]);
    free(yuv_image);

    return 0;
}