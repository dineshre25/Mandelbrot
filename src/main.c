/**
 * @file main.c
 * @brief Main entry point for the mandelbrot application.
 * @author K. Desnos
 * @date 2026.09.15
 */

#include <stdio.h>
#include <stdlib.h>
#include <omp.h>

#include "md5.h"
#include "clock.h"
#include "yuvDisplay.h"
#include "mandelbrot.h"

// #define MAX_ITER 75 -- defined on mandelbrot.h
#define NB_THREADS 8

int stopThreads = 0;

int main(int argc, char *argv[])
{
    // set the number of threads used on OpemMP
    int nb_threads = (argc > 1) ? atoi(argv[1]) : NB_THREADS;
    omp_set_max_active_levels(2);                               // Autorise le parallélisme imbriqué (niveau 2)
    omp_set_num_threads(nb_threads);

    // initalize YUV values
    initMandelbrotLUT(MAX_ITER);

    // Initialize display
    yuvDisplayInit(0, DISPLAY_W, DISPLAY_H);

    // Allocate double buffer for the Mandelbrot set array
    unsigned int *mandel_buf[2];
    for (int b = 0; b < 2; b++)
    {
        mandel_buf[b] = (unsigned int *)malloc(DISPLAY_H * DISPLAY_W * sizeof(unsigned int));
        if (mandel_buf[b] == NULL)
        {
            fprintf(stderr, "Memory allocation failed for mandel_buf[%d]\n", b);
            return 1;
        }
    }

    // Allocate memory for the YUV image
    unsigned char *yuv_image = (unsigned char *)malloc(DISPLAY_H * DISPLAY_W * 3 * sizeof(unsigned char));
    if (yuv_image == NULL)
    {
        fprintf(stderr, "Memory allocation failed for yuv_image\n");
        return 1;
    }

    // Cumulative time and steps
    double cumulativeTime = 0;
    unsigned int cumulativeSteps = 0;

    unsigned int originIndex = 0;
    unsigned int destinationIndex = 1;
    while (!stopThreads)
    {
        // Get current origin and destination
        TrajectoryPoint *origin = &trajectory[originIndex];
        TrajectoryPoint *destination = &trajectory[destinationIndex];

        // Reset timing for this waypoint segment.
        startTiming(0);

        // Print the mandelbrot for the given waypoints
        unsigned int step = 0;
        int curr = 0;
        int prev = 1;

        // 1. PROLOGUE : calcul + YUV + affichage de la frame 0 dans mandel_buf[0]
        if (destination->steps > 0 && !stopThreads)
        {
            double xMin = creal(origin->center) - origin->length / 2;
            double xMax = creal(origin->center) + origin->length / 2;
            double yMin = cimag(origin->center) - origin->length / 2;
            double yMax = cimag(origin->center) + origin->length / 2;

            omp_set_num_threads(nb_threads);
            fillMandelbrot(mandel_buf[curr], DISPLAY_H, DISPLAY_W, xMin, xMax, yMin, yMax, MAX_ITER);
            mandelbrotToYUV(mandel_buf[curr], yuv_image, DISPLAY_H, DISPLAY_W);
            yuvDisplay(0, yuv_image, yuv_image + DISPLAY_H * DISPLAY_W, yuv_image + (unsigned int)(1.5 * DISPLAY_H * DISPLAY_W));

            prev = curr;
            curr = 1 - curr;
            step = 1;
        }

        // 2. RÉGIME PERMANENT : MD5(prev) en parallèle de Mandelbrot+YUV(curr)
        for (; step < destination->steps && !stopThreads; step++)
        {
            double ratio = (double)step / (double)destination->steps;
            complex double center = (destination->center - origin->center) * ratio + origin->center;
            double delta = (destination->length - origin->length) * ratio + origin->length;
            double xMin = creal(center) - delta / 2;
            double xMax = creal(center) + delta / 2;
            double yMin = cimag(center) - delta / 2;
            double yMax = cimag(center) + delta / 2;

            if (nb_threads == 1)
            {
                MD5_Update(DISPLAY_H * DISPLAY_W * sizeof(unsigned int), mandel_buf[prev]);
                fillMandelbrot(mandel_buf[curr], DISPLAY_H, DISPLAY_W, xMin, xMax, yMin, yMax, MAX_ITER);
                mandelbrotToYUV(mandel_buf[curr], yuv_image, DISPLAY_H, DISPLAY_W);
            }
            else
            {
                #pragma omp parallel sections num_threads(2)
                {
                    #pragma omp section
                    {
                        // Les boucles internes utilisent les (nb_threads - 1) threads restants
                        omp_set_num_threads(nb_threads - 1);
                        fillMandelbrot(mandel_buf[curr], DISPLAY_H, DISPLAY_W, xMin, xMax, yMin, yMax, MAX_ITER);
                        mandelbrotToYUV(mandel_buf[curr], yuv_image, DISPLAY_H, DISPLAY_W);
                    }

                    #pragma omp section
                    {
                        MD5_Update(DISPLAY_H * DISPLAY_W * sizeof(unsigned int), mandel_buf[prev]);
                    }
                }
            }

            // Affichage sur le thread principal (après la barrière implicite des sections)
            yuvDisplay(0, yuv_image, yuv_image + DISPLAY_H * DISPLAY_W, yuv_image + (unsigned int)(1.5 * DISPLAY_H * DISPLAY_W));

            prev = curr;
            curr = 1 - curr;
        }

        // 3. ÉPILOGUE : MD5 de la toute dernière frame du segment
        if (step > 0)
        {
            MD5_Update(DISPLAY_H * DISPLAY_W * sizeof(unsigned int), mandel_buf[prev]);
        }

        // Display clock
        unsigned int time = stopTiming(0);
        double elapsedSeconds = time / 1000000.0;
        cumulativeTime += elapsedSeconds;
        cumulativeSteps += step;
        double fps = step / elapsedSeconds;
        double cumulativeFps = cumulativeSteps / cumulativeTime;
        printf("FPS: %.2f (global: %.2f)\n", fps, cumulativeFps);

        // Increment trajectory
        originIndex = (originIndex + 1) % trajectoryLength;
        destinationIndex = (destinationIndex + 1) % trajectoryLength;
    }

    // Finalize display
    yuvFinalize(0);

    free(mandel_buf[0]);
    free(mandel_buf[1]);
    free(yuv_image);

    return 0;
}