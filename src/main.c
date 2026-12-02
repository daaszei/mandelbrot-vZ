#include <stdio.h>
#include <stdlib.h>

#include <xdc/std.h>
#include <xdc/runtime/System.h>
#include <xdc/runtime/Timestamp.h>
#include <xdc/runtime/Types.h>

#include "md5.h"
#include "mandelbrot.h"

#define MAX_ITER 75

/* Buffers alloués en mémoire DDR3 partagée (5.5 Mio au total pour 1024x1024), alignés sur 128 B */
#pragma DATA_SECTION(mandelbrot_set, ".ddr3_mem")
#pragma DATA_ALIGN(mandelbrot_set, 128)
static unsigned int mandelbrot_set[DISPLAY_H * DISPLAY_W];

#pragma DATA_SECTION(yuv_image, ".ddr3_mem")
#pragma DATA_ALIGN(yuv_image, 128)
static unsigned char yuv_image[(DISPLAY_H * DISPLAY_W * 3) / 2];

int main(void)
{
    initYUVLut(MAX_ITER);

    Types_FreqHz freq;
    Timestamp_getFreq(&freq); /* 1 000 000 000 Hz sur C6678 */

    double cumulativeTime = 0.0;
    unsigned int cumulativeSteps = 0;
    unsigned int originIndex;

    System_printf("Starting Mandelbrot on C6678 (%dx%d) with %d OpenMP thread(s)...\n",
                  DISPLAY_W, DISPLAY_H, NUM_THREADS);
    System_flush();

    for (originIndex = 0; originIndex < trajectoryLength; originIndex++)
    {
        unsigned int destinationIndex = (originIndex + 1) % trajectoryLength;
        TrajectoryPoint *origin = &trajectory[originIndex];
        TrajectoryPoint *destination = &trajectory[destinationIndex];

        double segmentTime = 0.0;
        unsigned int step;

        for (step = 0; step < destination->steps; step++)
        {
            double ratio = (double)step / (double)destination->steps;
            double center_r = (destination->center_r - origin->center_r) * ratio + origin->center_r;
            double center_i = (destination->center_i - origin->center_i) * ratio + origin->center_i;
            double delta = (destination->length - origin->length) * ratio + origin->length;

            double xMin = center_r - delta / 2.0;
            double xMax = center_r + delta / 2.0;
            double yMin = center_i - delta / 2.0;
            double yMax = center_i + delta / 2.0;

            /* Mesure par image pour éviter tout débordement du compteur 32 bits à 1 GHz */
            UInt32 t_start = Timestamp_get32();

            fillMandelbrot(mandelbrot_set, DISPLAY_H, DISPLAY_W, xMin, xMax, yMin, yMax, MAX_ITER);
            MD5_Update(DISPLAY_H * DISPLAY_W * sizeof(unsigned int), mandelbrot_set);
            mandelbrotToYUV(yuv_image, mandelbrot_set, DISPLAY_H, DISPLAY_W, MAX_ITER);

            UInt32 t_end = Timestamp_get32();
            UInt32 elapsedCycles = (t_end >= t_start) ? (t_end - t_start) : (0xFFFFFFFFU - t_start + t_end + 1U);
            segmentTime += (double)elapsedCycles / (double)freq.lo;
        }

        cumulativeTime += segmentTime;
        cumulativeSteps += destination->steps;

        double fps = (double)destination->steps / segmentTime;
        double cumulativeFps = (double)cumulativeSteps / cumulativeTime;

        System_printf("Segment %u - FPS: %.2f (global: %.2f)\n", originIndex, fps, cumulativeFps);
        System_flush();
    }

    System_printf("Finished. Final global FPS: %.2f\n", (double)cumulativeSteps / cumulativeTime);
    System_flush();

    return 0;
}