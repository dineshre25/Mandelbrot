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

// #define MAX_ITER 75 -- defined in mandelbrot.h
#define NB_THREADS 8

int stopThreads = 0;

int main(int argc, char *argv[])
{
    omp_set_num_threads(NB_THREADS);

    // Initialize YUV LUT
    initMandelbrotLUT(MAX_ITER);

    // Initialize display
    yuvDisplayInit(0, DISPLAY_W, DISPLAY_H);

    // Allocate double buffers for mandelbrot set and yuv image
    unsigned int *mandel_buf[2];
    unsigned char *yuv_buf[2];
    for (int b = 0; b < 2; b++)
    {
        mandel_buf[b] = (unsigned int *)malloc(DISPLAY_H * DISPLAY_W * sizeof(unsigned int));
        yuv_buf[b]    = (unsigned char *)malloc(DISPLAY_H * DISPLAY_W * 3 * sizeof(unsigned char));
        if (mandel_buf[b] == NULL || yuv_buf[b] == NULL)
        {
            fprintf(stderr, "Memory allocation failed for buffer %d\n", b);
            return 1;
        }
    }

    // Allocate x_coords once (avoids VLA on DSP task stack)
    double *x_coords = (double *)malloc(DISPLAY_H * sizeof(double));
    if (x_coords == NULL)
    {
        fprintf(stderr, "Memory allocation failed for x_coords\n");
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

        unsigned int steps_done = 0;
        double yMin = 0.0, yMax = 0.0;
        int valid = 0;
        int next_row = 0;
        int stop_flag = 0;

        #pragma omp parallel
        {
            int tid = omp_get_thread_num();
            int nthreads = omp_get_num_threads();
            int curr = 0;
            int prev = 1;

            // 1. PROLOGUE: compute frame 0 (Mandelbrot + YUV) into buf[0]
            #pragma omp single
            {
                stop_flag = stopThreads;
                if (destination->steps > 0 && !stop_flag)
                {
                    double xMin = creal(origin->center) - origin->length / 2;
                    double xMax = creal(origin->center) + origin->length / 2;
                    yMin = cimag(origin->center) - origin->length / 2;
                    yMax = cimag(origin->center) + origin->length / 2;

                    if (xMin + (xMax - xMin) * 1.0 / (DISPLAY_H - 1) == xMin ||
                        yMin + (yMax - yMin) * 1.0 / (DISPLAY_W - 1) == yMin)
                    {
                        fprintf(stderr, "Range is too small for sufficient precision\n");
                        valid = 0;
                    }
                    else
                    {
                        for (unsigned int i = 0; i < DISPLAY_H; i++)
                            x_coords[i] = xMin + (xMax - xMin) * i / (DISPLAY_H - 1);
                        valid = 1;
                    }

                    next_row = 0;
                    steps_done = 1;
                }
            } // implicit barrier

            if (destination->steps > 0 && !stop_flag)
            {
                if (valid)
                {
                    fillMandelbrot(mandel_buf[curr], yuv_buf[curr], x_coords,
                                   DISPLAY_H, DISPLAY_W, yMin, yMax, MAX_ITER, &next_row);
                }

                #pragma omp barrier
                prev = curr;
                curr = 1 - curr;

                // 2. STEADY STATE: MD5(prev) || Display(prev) || (Mandelbrot+YUV)(curr)
                for (unsigned int step = 1; step < destination->steps; step++)
                {
                    #pragma omp single
                    {
                        stop_flag = stopThreads;
                        if (!stop_flag)
                        {
                            double ratio = (double)step / (double)destination->steps;
                            complex double center = (destination->center - origin->center) * ratio + origin->center;
                            double delta = (destination->length - origin->length) * ratio + origin->length;
                            double xMin = creal(center) - delta / 2;
                            double xMax = creal(center) + delta / 2;
                            yMin = cimag(center) - delta / 2;
                            yMax = cimag(center) + delta / 2;

                            if (xMin + (xMax - xMin) * 1.0 / (DISPLAY_H - 1) == xMin ||
                                yMin + (yMax - yMin) * 1.0 / (DISPLAY_W - 1) == yMin)
                            {
                                fprintf(stderr, "Range is too small for sufficient precision\n");
                                valid = 0;
                            }
                            else
                            {
                                for (unsigned int i = 0; i < DISPLAY_H; i++)
                                    x_coords[i] = xMin + (xMax - xMin) * i / (DISPLAY_H - 1);
                                valid = 1;
                            }

                            next_row = 0;
                            steps_done = step + 1;
                        }
                    } // implicit barrier

                    if (stop_flag)
                        break;

                    if (nthreads == 1)
                    {
                        MD5_Update(md5_size, mandel_buf[prev]);
                        yuvDisplay(0, yuv_buf[prev], yuv_buf[prev] + u_off, yuv_buf[prev] + v_off);
                    }
                    else if (tid == 0)
                    {
                        // Core 0 owns all CIO file/console I/O (md5.txt)
                        MD5_Update(md5_size, mandel_buf[prev]);
                    }
                    else if (tid == 1)
                    {
                        yuvDisplay(0, yuv_buf[prev], yuv_buf[prev] + u_off, yuv_buf[prev] + v_off);
                    }

                    // All available cores pull 4-row chunks for curr
                    if (valid)
                    {
                        fillMandelbrot(mandel_buf[curr], yuv_buf[curr], x_coords,
                                       DISPLAY_H, DISPLAY_W, yMin, yMax, MAX_ITER, &next_row);
                    }

                    #pragma omp barrier
                    prev = curr;
                    curr = 1 - curr;
                }

                // 3. EPILOGUE: MD5 + Display for the last frame of the segment
                if (nthreads == 1)
                {
                    MD5_Update(md5_size, mandel_buf[prev]);
                    yuvDisplay(0, yuv_buf[prev], yuv_buf[prev] + u_off, yuv_buf[prev] + v_off);
                }
                else if (tid == 0)
                {
                    MD5_Update(md5_size, mandel_buf[prev]);
                }
                else if (tid == 1)
                {
                    yuvDisplay(0, yuv_buf[prev], yuv_buf[prev] + u_off, yuv_buf[prev] + v_off);
                }
            }
        } // implicit Join barrier

        unsigned int time = stopTiming(0);
        double elapsedSeconds = time / 1000000.0;
        cumulativeTime += elapsedSeconds;
        cumulativeSteps += steps_done;
        double fps = steps_done / elapsedSeconds;
        double cumulativeFps = cumulativeSteps / cumulativeTime;
        printf("FPS: %.2f (global: %.2f)\n", fps, cumulativeFps);

        originIndex = (originIndex + 1) % trajectoryLength;
        destinationIndex = (destinationIndex + 1) % trajectoryLength;
    }

    yuvFinalize(0);

    for (int b = 0; b < 2; b++)
    {
        free(mandel_buf[b]);
        free(yuv_buf[b]);
    }
    free(x_coords);

    return 0;
}