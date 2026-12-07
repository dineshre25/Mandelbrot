/**
 * @file main.c
 * @brief Main entry point for the mandelbrot application (TI C6678 branch).
 * @author K. Desnos
 * @date 2026.09.15
 */

#include <stdio.h>
#include <stdlib.h>
#include <ti/runtime/openmp/omp.h>

#include "md5.h"
#include "clock.h"
#include "yuvDisplay.h"
#include "mandelbrot.h"

// Change to 1, 2, 4, or 8 for TI C6678 scaling tests
#define NB_THREADS 8

int stopThreads = 0;

int main(int argc, char *argv[])
{
    omp_set_num_threads(NB_THREADS);

    // Initialize YUV LUT
    initMandelbrotLUT(MAX_ITER);

    // Initialize display
    yuvDisplayInit(0, DISPLAY_W, DISPLAY_H);

    // Allocate buffers once before the loop (single buffer saves 4 MB in DDR3)
    unsigned int *mandelbrot_set = (unsigned int *)malloc(DISPLAY_H * DISPLAY_W * sizeof(unsigned int));
    if (mandelbrot_set == NULL)
    {
        fprintf(stderr, "Memory allocation failed for mandelbrot_set\n");
        return 1;
    }

    unsigned char *yuv_image = (unsigned char *)malloc(DISPLAY_H * DISPLAY_W * 3 * sizeof(unsigned char));
    if (yuv_image == NULL)
    {
        fprintf(stderr, "Memory allocation failed for yuv_image\n");
        return 1;
    }

    const unsigned long md5_size = DISPLAY_H * DISPLAY_W * sizeof(unsigned int);
    const unsigned int u_off = DISPLAY_H * DISPLAY_W;
    const unsigned int v_off = (unsigned int)(1.5 * DISPLAY_H * DISPLAY_W);

    double cumulativeTime = 0;
    unsigned int cumulativeSteps = 0;

    unsigned int originIndex = 0;
    unsigned int destinationIndex = 1;

    while (!stopThreads)
    {
        TrajectoryPoint *origin = &trajectory[originIndex];
        TrajectoryPoint *destination = &trajectory[destinationIndex];

        startTiming(0);

        unsigned int step;
        for (step = 0; step < destination->steps && !stopThreads; step++)
        {
            double ratio = (double)step / (double)destination->steps;

            complex double center = (destination->center - origin->center) * ratio + origin->center;
            double delta = (destination->length - origin->length) * ratio + origin->length;
            double xMin = creal(center) - delta / 2;
            double xMax = creal(center) + delta / 2;
            double yMin = cimag(center) - delta / 2;
            double yMax = cimag(center) + delta / 2;

            // 1. Calcul Mandelbrot sur TOUS les NB_THREADS cœurs DSP (pas de parallélisme imbriqué)
            fillMandelbrot(mandelbrot_set, DISPLAY_H, DISPLAY_W, xMin, xMax, yMin, yMax, MAX_ITER);

            // 2. Superposition MD5 || (YUV + Display) : les deux lisent mandelbrot_set sans conflit
            if (NB_THREADS == 1)
            {
                MD5_Update(md5_size, mandelbrot_set);
                mandelbrotToYUV(mandelbrot_set, yuv_image, DISPLAY_H, DISPLAY_W);
                yuvDisplay(0, yuv_image, yuv_image + u_off, yuv_image + v_off);
            }
            else
            {
                #pragma omp parallel num_threads(2)
                {
                    int tid = omp_get_thread_num();

                    if (tid == 0)
                    {
                        // Tourne sur 1 cœur (nested désactivé sur C6678) en parallèle du MD5
                        mandelbrotToYUV(mandelbrot_set, yuv_image, DISPLAY_H, DISPLAY_W);
                        yuvDisplay(0, yuv_image, yuv_image + u_off, yuv_image + v_off);
                    }
                    else if (tid == 1)
                    {
                        MD5_Update(md5_size, mandelbrot_set);
                    }
                }
            }
        }

        // Display clock
        unsigned int time = stopTiming(0);
        double elapsedSeconds = time / 1000000.0;
        cumulativeTime += elapsedSeconds;
        cumulativeSteps += step;
        double fps = step / elapsedSeconds;
        double cumulativeFps = cumulativeSteps / cumulativeTime;
        printf("FPS: %.2f (global: %.2f)\n", fps, cumulativeFps);

        originIndex = (originIndex + 1) % trajectoryLength;
        destinationIndex = (destinationIndex + 1) % trajectoryLength;
    }

    yuvFinalize(0);

    free(mandelbrot_set);
    free(yuv_image);

    return 0;
}
