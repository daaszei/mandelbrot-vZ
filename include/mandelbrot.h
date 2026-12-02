#ifndef MANDELBROT_H
#define MANDELBROT_H

/* Résolution de référence du projet (1024 x 1024) pour préserver les MD5 */
#ifndef DISPLAY_W
#define DISPLAY_W 1024
#endif

#ifndef DISPLAY_H
#define DISPLAY_H 1024
#endif

/* Nombre de threads OpenMP : surchargé par -DNUM_THREADS=X (1, 2, 4, 8 sur C6678) */
#ifndef NUM_THREADS
#define NUM_THREADS 8
#endif

typedef struct {
    double center_r;
    double center_i;
    double length;
    unsigned int steps;
} TrajectoryPoint;

extern unsigned int trajectoryLength;
extern TrajectoryPoint trajectory[];

void initYUVLut(unsigned int max_iter);
unsigned int mandelbrot(double cr, double ci, unsigned int max_iter);
void fillMandelbrot(unsigned int *mandelbrot_set, unsigned int width, unsigned int height,
                    double x_min, double x_max, double y_min, double y_max, unsigned int max_iter);
void mandelbrotToYUV(unsigned char *yuv_image, const unsigned int *mandelbrot_set,
                     unsigned int width, unsigned int height, unsigned int max_iter);

#endif /* MANDELBROT_H */