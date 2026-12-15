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
    omp_set_num_threads(nb_threads);

    // Allow 2-level nested OpenMP parallelism (outer pipeline + inner fillMandelbrot)
    omp_set_max_active_levels(2);
  

    //Precompute the YUV color lookup table once at startup according to nbof iteration
    initMandelbrotLUT(MAX_ITER);

    // Initialize display
    yuvDisplayInit(0, DISPLAY_W, DISPLAY_H);

    // Allocate memory for double buffer Mandelbrot set array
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

    // Allocate memory for YUV image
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

        // calculate frame 0 - mandel_buf[0]
        if (destination->steps > 0 && !stopThreads)
        {
            double xMin = creal(origin->center) - origin->length / 2;
            double xMax = creal(origin->center) + origin->length / 2;
            double yMin = cimag(origin->center) - origin->length / 2;
            double yMax = cimag(origin->center) + origin->length / 2;

            omp_set_num_threads(nb_threads);
            fillMandelbrot(mandel_buf[curr], DISPLAY_H, DISPLAY_W, xMin, xMax, yMin, yMax, MAX_ITER);

            prev = 0;
            curr = 1;
            step = 1;
        }

        // YUV+Display(prev) - MD5(prev) - Mandelbrot(curr)
        for (; step < destination->steps && !stopThreads; step++)
        {
            double ratio = (double)step / (double)destination->steps;
            complex double center = (destination->center - origin->center) * ratio + origin->center;
            double delta = (destination->length - origin->length) * ratio + origin->length;
            double xMin = creal(center) - delta / 2;
            double xMax = creal(center) + delta / 2;
            double yMin = cimag(center) - delta / 2;
            double yMax = cimag(center) + delta / 2;

            if (nb_threads < 3)
            {
                //Fallback 
                omp_set_num_threads(nb_threads);
                MD5_Update(DISPLAY_H * DISPLAY_W * sizeof(unsigned int), mandel_buf[prev]);
                mandelbrotToYUV(mandel_buf[prev], yuv_image, DISPLAY_H, DISPLAY_W);
                yuvDisplay(0, yuv_image, yuv_image + DISPLAY_H * DISPLAY_W, yuv_image + (unsigned int)(1.5 * DISPLAY_H * DISPLAY_W));
                fillMandelbrot(mandel_buf[curr], DISPLAY_H, DISPLAY_W, xMin, xMax, yMin, yMax, MAX_ITER);
            }
            else
            {
                #pragma omp parallel num_threads(3)
                {
                    int tid = omp_get_thread_num();

                    if (tid == 0)
                    {
                        // Main thread : YUV calculation + Display
                        omp_set_num_threads(1);
                        mandelbrotToYUV(mandel_buf[prev], yuv_image, DISPLAY_H, DISPLAY_W);
                        yuvDisplay(0, yuv_image, yuv_image + DISPLAY_H * DISPLAY_W, yuv_image + (unsigned int)(1.5 * DISPLAY_H * DISPLAY_W));
                    }
                    else if (tid == 1)
                    {
                        // Thread 1 : MD5 on mandel_buf[prev]
                        MD5_Update(DISPLAY_H * DISPLAY_W * sizeof(unsigned int), mandel_buf[prev]);
                    }
                    else if (tid == 2)
                    {
                        // Thread 2 : fillMandelbrot on mandel_buf[curr] with (nb_threads - 2) remaining threads
                        omp_set_num_threads(nb_threads - 2);
                        fillMandelbrot(mandel_buf[curr], DISPLAY_H, DISPLAY_W, xMin, xMax, yMin, yMax, MAX_ITER);
                    }
                }
                //implicit barrier
            }

            prev = curr;
            curr = 1 - curr;
        }

        // MD5 + YUV + Display for the last frame - mandel_buf[prev]
        if (step > 0)
        {
            if (nb_threads == 1)
            {
                //falback
                MD5_Update(DISPLAY_H * DISPLAY_W * sizeof(unsigned int), mandel_buf[prev]);
                mandelbrotToYUV(mandel_buf[prev], yuv_image, DISPLAY_H, DISPLAY_W);
                yuvDisplay(0, yuv_image, yuv_image + DISPLAY_H * DISPLAY_W, yuv_image + (unsigned int)(1.5 * DISPLAY_H * DISPLAY_W));
            }
            else
            {
                #pragma omp parallel num_threads(2)
                {
                    int tid = omp_get_thread_num();

                    if (tid == 0)
                    {
                        omp_set_num_threads(1);
                        mandelbrotToYUV(mandel_buf[prev], yuv_image, DISPLAY_H, DISPLAY_W);
                        yuvDisplay(0, yuv_image, yuv_image + DISPLAY_H * DISPLAY_W, yuv_image + (unsigned int)(1.5 * DISPLAY_H * DISPLAY_W));
                    }
                    else if (tid == 1)
                    {
                        MD5_Update(DISPLAY_H * DISPLAY_W * sizeof(unsigned int), mandel_buf[prev]);
                    }
                }
            }
        }

        // Restaure nb_threads on the main thread
        omp_set_num_threads(nb_threads);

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