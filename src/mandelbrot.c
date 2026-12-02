#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#ifdef __TI_COMPILER_VERSION__
#include <ti/runtime/openmp/omp.h>
#else
#include <omp.h>
#endif

#include "mandelbrot.h"

const unsigned char YUV_IN_COLOR[3]  = {0, 128, 128};
const unsigned char YUV_MIN_COLOR[3] = {22, 228, 111};
const unsigned char YUV_MAX_COLOR[3] = {72, 84, 255};

static unsigned char YUV_LUT[76][3];

unsigned int trajectoryLength = 5;

/* Points de trajectoire sans <complex.h> (100% compatible TI cl6x et GCC/Clang) */
TrajectoryPoint trajectory[] = {
    { 0.00, 0.00, 4.00, 100},
    {-0.50, 0.00, 2.00,  50},
    {-0.75, 0.10, 1.00,  50},
    {-1.00, 0.25, 0.50,  50},
    {-1.00, 0.30, 0.25, 100}
};

void initYUVLut(unsigned int max_iter)
{
    unsigned int iter;
    for (iter = 0; iter <= max_iter; iter++) {
        if (iter >= max_iter) {
            YUV_LUT[iter][0] = YUV_IN_COLOR[0];
            YUV_LUT[iter][1] = YUV_IN_COLOR[1];
            YUV_LUT[iter][2] = YUV_IN_COLOR[2];
        } else {
            double t = sqrt((double)iter / (double)max_iter);
            YUV_LUT[iter][0] = (unsigned char)((1.0 - t) * YUV_MIN_COLOR[0] + t * YUV_MAX_COLOR[0]);
            YUV_LUT[iter][1] = (unsigned char)((1.0 - t) * YUV_MIN_COLOR[1] + t * YUV_MAX_COLOR[1]);
            YUV_LUT[iter][2] = (unsigned char)((1.0 - t) * YUV_MIN_COLOR[2] + t * YUV_MAX_COLOR[2]);
        }
    }
}

unsigned int mandelbrot(double cr, double ci, unsigned int max_iter)
{
    double zr = 0.0, zi = 0.0;
    double zr2 = 0.0, zi2 = 0.0;
    unsigned int iter = 0;

    while (zr2 + zi2 <= 4.0 && iter < max_iter) {
        zi = 2.0 * zr * zi + ci;
        zr = zr2 - zi2 + cr;
        zr2 = zr * zr;
        zi2 = zi * zi;
        iter++;
    }
    return iter;
}

void fillMandelbrot(unsigned int *mandelbrot_set, unsigned int width, unsigned int height,
                    double x_min, double x_max, double y_min, double y_max, unsigned int max_iter)
{
    if (x_min + (x_max - x_min) * 1.0 / (width - 1) == x_min ||
        y_min + (y_max - y_min) * 1.0 / (height - 1) == y_min) {
        fprintf(stderr, "Range is too small for sufficient precision\n");
        return;
    }

    double dy = (y_max - y_min) / (height - 1);
    double dx = (x_max - x_min) / (width - 1);
    int j;

    /* Sur C6678, tester NUM_THREADS = 1, 2, 4, 8 et comparer schedule(dynamic, 1) vs guided */
    #pragma omp parallel for num_threads(NUM_THREADS) schedule(dynamic, 1)
    for (j = 0; j < (int)height; j++) {
        double y = y_min + dy * j;
        unsigned int i;
        for (i = 0; i < width; i++) {
            double x = x_min + dx * i;
            mandelbrot_set[j * width + i] = mandelbrot(x, y, max_iter);
        }
    }
}

void mandelbrotToYUV(unsigned char *yuv_image, const unsigned int *mandelbrot_set,
                     unsigned int width, unsigned int height, unsigned int max_iter)
{
    unsigned int frame_size = width * height;
    unsigned char *y = yuv_image;
    unsigned char *u = yuv_image + frame_size;
    unsigned char *v = yuv_image + frame_size + (frame_size / 4);
    unsigned int j, i;

    for (j = 0; j < height; j += 2) {
        for (i = 0; i < width; i += 2) {
            unsigned int u_val = 0;
            unsigned int v_val = 0;
            unsigned int jj, ii;
            for (jj = 0; jj < 2; jj++) {
                for (ii = 0; ii < 2; ii++) {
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