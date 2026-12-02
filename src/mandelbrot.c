/**
 * @file mandelbrot.c
 * @brief Implementation of the mandelbrot application.
 * @author K. Desnos
 * @date 2026.09.15
 */

#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#ifdef __TI_COMPILER_VERSION__
#include <ti/runtime/openmp/omp.h>
#else
#include <omp.h>
#endif

#include "mandelbrot.h"

#define NB_THREADS 16


const unsigned char *YUV_IN_COLOR = (const unsigned char[]){0, 128, 128};   // YUV representation of black
const unsigned char *YUV_MIN_COLOR = (const unsigned char[]){22, 228, 111}; // YUV representation of black
const unsigned char *YUV_MAX_COLOR = (const unsigned char[]){72, 84, 255};  // YUV representation of Red
// Table de correspondance (LUT) précalculée : [iter][0=Y, 1=U, 2=V]
static unsigned char YUV_LUT[76][3];
/**
 * @brief Length of the trajectory array.
 */
unsigned int trajectoryLength = 5;

/**
 * @brief Array of trajectory points for exploring the Mandelbrot set.
 */
TrajectoryPoint trajectory[] = {
    {0.0 + 0.0 * I, 4.0, 100},
    {-0.5 + 0.0 * I, 2.0, 50},
    {-0.75 + 0.1 * I, 1.0, 50},
    {-1.00 + 0.25 * I, 0.5, 50},
    {-1.00 + 0.3 * I, 0.25, 100}};

void initYUVLut(unsigned int max_iter)
{
    for (unsigned int iter = 0; iter <= max_iter; iter++)
    {
        if (iter >= max_iter)
        {
            YUV_LUT[iter][0] = YUV_IN_COLOR[0];
            YUV_LUT[iter][1] = YUV_IN_COLOR[1];
            YUV_LUT[iter][2] = YUV_IN_COLOR[2];
        }
        else
        {
            double t = sqrt((double)iter / max_iter);
            YUV_LUT[iter][0] = (unsigned char)((1.0 - t) * YUV_MIN_COLOR[0] + t * YUV_MAX_COLOR[0]);
            YUV_LUT[iter][1] = (unsigned char)((1.0 - t) * YUV_MIN_COLOR[1] + t * YUV_MAX_COLOR[1]);
            YUV_LUT[iter][2] = (unsigned char)((1.0 - t) * YUV_MIN_COLOR[2] + t * YUV_MAX_COLOR[2]);
        }
    }
}
// Amélioration : Eviter un sqrt() dans une boucle
unsigned int mandelbrot(double cr, double ci, unsigned int max_iter)
{
    double zr = 0.0, zi = 0.0;
    double zr2 = 0.0, zi2 = 0.0;
    unsigned int iter = 0;

    while (zr2 + zi2 <= 4.0 && iter < max_iter)
    {
        zi = 2.0 * zr * zi + ci;
        zr = zr2 - zi2 + cr;
        zr2 = zr * zr;
        zi2 = zi * zi;
        iter++;
    }

    return iter;
}

// Afin d'ameliorer : Extraction des invariants + parallelisation de la boucle for
void fillMandelbrot(unsigned int *mandelbrot_set, unsigned int width, unsigned int height, double x_min, double x_max, double y_min, double y_max, unsigned int max_iter)
// A chaque itération de la boucle 
{
    // Check that the precision of the complex number is sufficient for the given range
    if (x_min + (x_max - x_min) * 1.0 / (width - 1) == x_min || y_min + (y_max - y_min) * 1.0 / (height - 1) == y_min)
    {
        fprintf(stderr, "Range is too small for sufficient precision\n");
        return;
    }

    // on fait les calculs avant la boucle
    double dy=(y_max - y_min)/(height-1);
    double dx=(x_max-x_min)/(width-1);

    #pragma omp parallel for num_threads(NB_THREADS) schedule(dynamic, 1)
    for (unsigned int j = 0; j < height; j++)
    {
        //y est seulement en fonction de j donc inutile de le calculer à chaque i 
        double y = y_min + dy * j;

        for (unsigned int i = 0; i < width; i++)
        {
            double x = x_min + dx * i;
            
            mandelbrot_set[j * width + i] = mandelbrot(x, y, max_iter);
        }
    }
}

// mettre les free et malloc dans le main pour eviter de les faire à chaque fois
void mandelbrotToYUV(unsigned char *yuv_image, const unsigned int *mandelbrot_set, unsigned int width, unsigned int height, unsigned int max_iter)
{
    unsigned char *y = yuv_image;
    unsigned char *u = yuv_image + width * height;
    unsigned char *v = yuv_image + (unsigned int)(1.5 * width * height);

    // parallelisation de la conversion YUV
    #pragma omp parallel for schedule(static, 1) num_threads(NB_THREADS)
    for (unsigned int j = 0; j < height; j += 2)
    {
        for (unsigned int i = 0; i < width; i += 2)
        {
            unsigned int u_val = 0;
            unsigned int v_val = 0;

            for (unsigned int jj = 0; jj < 2; jj++)
            {
                for (unsigned int ii = 0; ii < 2; ii++)
                {
                    unsigned int idx = (j + jj) * width + (i + ii);
                    unsigned int iter = mandelbrot_set[idx];

                    y[idx] = YUV_LUT[iter][0];
                    u_val += YUV_LUT[iter][1];
                    v_val += YUV_LUT[iter][2];
                }
            }

            u[(j / 2) * (width / 2) + (i / 2)] = u_val / 4;
            v[(j / 2) * (width / 2) + (i / 2)] = v_val / 4;
        }
    }
}