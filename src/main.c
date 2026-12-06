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
#define ENABLE_BENCHMARK 1

int stopThreads = 0;

int main(int argc, char *argv[])
{
    // set the number of threads used on OpemMP
    omp_set_num_threads(NB_THREADS);

    // initalize YUV values
    initMandelbrotLUT(MAX_ITER);

    // Initialize display
    yuvDisplayInit(0, DISPLAY_W, DISPLAY_H);

    // Initialize MD5 context
    MD5_CTX_Buffer bctx;
    MD5_Buffer_Init(&bctx);

    // Allocate memory for the Mandelbrot set array
    unsigned int *mandelbrot_set = (unsigned int *)malloc(DISPLAY_H * DISPLAY_W * sizeof(unsigned int));
    if (mandelbrot_set == NULL)
    {
        fprintf(stderr, "Memory allocation failed for mandelbrot_set\n");
        return 1;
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

    #pragma omp parallel
    {
    #pragma omp master// One of the threads take the control of the main loop
    {
    while (!stopThreads)
    {
        // Get current origin and destination
        TrajectoryPoint *origin = &trajectory[originIndex];
        TrajectoryPoint *destination = &trajectory[destinationIndex];

        // Reset timing for this waypoint segment.
        startTiming(0);

        // Print the mandelbrot for the given waypoints
        unsigned int step;
        for (step = 0; step < destination->steps && !stopThreads; step++)
        {

            // Progression to next waypoint
            double ratio = (double)step / (double)destination->steps;

            // Compute current mandelbrot settings
            complex double center = (destination->center - origin->center) * ratio + origin->center;
            double delta = (destination->length - origin->length) * ratio + origin->length;
            double xMin = creal(center) - delta / 2;
            double xMax = creal(center) + delta / 2;
            double yMin = cimag(center) - delta / 2;
            double yMax = cimag(center) + delta / 2;

            // Compute mandelbrot
            #if ENABLE_BENCHMARK
            double t0 = omp_get_wtime();
            #endif
            fillMandelbrot(mandelbrot_set, DISPLAY_H, DISPLAY_W, xMin, xMax, yMin, yMax, MAX_ITER);

            // Compute MD5
            #if ENABLE_BENCHMARK
            double t1 = omp_get_wtime();
            #endif


            //MD5_Update
            unsigned int *frame = (unsigned int *)malloc(DISPLAY_H * DISPLAY_W * sizeof(unsigned int));
            if (frame == NULL) { fprintf(stderr, "task malloc failed\n");}
            unsigned int N=DISPLAY_H * DISPLAY_W;
            memcpy(frame, mandelbrot_set, N * sizeof(unsigned int));

            #pragma omp task firstprivate(frame, N) shared(bctx)
            {
                MD5_Update(&bctx, N * sizeof(unsigned int), frame);
                free(frame);
            }
            
            // Display mandelbrot
            #if ENABLE_BENCHMARK
            double t2 = omp_get_wtime();
            #endif
            mandelbrotToYUV(mandelbrot_set, yuv_image, DISPLAY_H, DISPLAY_W, MAX_ITER);

            #if ENABLE_BENCHMARK
            double t3 = omp_get_wtime();
            #endif
            yuvDisplay(0, yuv_image, yuv_image + DISPLAY_H * DISPLAY_W, yuv_image + (unsigned int)(1.5 * DISPLAY_H * DISPLAY_W));

            #if ENABLE_BENCHMARK
            double t4 = omp_get_wtime();
            if (step == 0)
            {
                printf("ms -> Mandelbrot: %.2f | MD5: %.2f | YUV: %.2f | Display: %.2f\n",
                    (t1 - t0) * 1e3, (t2 - t1) * 1e3, (t3 - t2) * 1e3, (t4 - t3) * 1e3);
            }
            #endif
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
    }
    }
    #pragma omp taskwait // Wait for all tasks to complete before proceeding

    // Close MD5 context
    MD5_Buffer_Close(&bctx);

    // Finalize display
    yuvFinalize(0);

    free(mandelbrot_set);
    free(yuv_image);

    return 0;
}