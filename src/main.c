/**
 * @file main.c
 * @brief Main entry point for the mandelbrot application.
 * @author K. Desnos
 * @date 2026.09.15
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

#include "md5.h"
#include "clock.h"
#include "yuvDisplay.h"
#include "mandelbrot.h"

#define MAX_ITER 75

int stopThreads = 0;

/**
 * @brief Boundaries of the complex-plane region to render for a single frame.
 */
typedef struct
{
    double xMin, xMax, yMin, yMax;
} FrameParams;

// Double buffer shared between the main thread and the fillMandelbrot worker
// thread, indexed by (frame index % 2) 
static FrameParams frameParams[2];                      // written by main and read by the worker
static unsigned int *mandelSet[2] = {NULL, NULL};       // written by the worker and read/freed by main
static int newSegmentFlag[2];                           // travels alongside frameParams for FPS correctness
static pthread_barrier_t barrier;

/**
 * @brief Computes the region of the complex plane to render for the next frame
 *
 * @param out Filled with the region boundaries for the next frame.
 * @return 1 if this frame is the first one of a new trajectory segment, 0 otherwise.
 */
static int nextFrameParams(FrameParams *out)
{
    static unsigned int originIndex = 0;
    static unsigned int destinationIndex = 1;
    static unsigned int step = 0;

    int newSegment = (step == 0);

    TrajectoryPoint *origin = &trajectory[originIndex];
    TrajectoryPoint *destination = &trajectory[destinationIndex];

    double ratio = (double)step / (double)destination->steps;
    complex double center = (destination->center - origin->center) * ratio + origin->center;
    double delta = (destination->length - origin->length) * ratio + origin->length;

    out->xMin = creal(center) - delta / 2;
    out->xMax = creal(center) + delta / 2;
    out->yMin = cimag(center) - delta / 2;
    out->yMax = cimag(center) + delta / 2;

    step++;
    if (step >= destination->steps)
    {
        step = 0;
        originIndex = (originIndex + 1) % trajectoryLength;
        destinationIndex = (destinationIndex + 1) % trajectoryLength;
    }

    return newSegment;
}

/**
 * @brief Worker thread computing fillMandelbrot
 *
 */
static void *fillMandelbrotWorker(void *arg)
{
    (void)arg;
    unsigned int k = 0;
    while (1)
    {
        pthread_barrier_wait(&barrier);
        if (stopThreads)
            break;

        FrameParams *p = &frameParams[k % 2];
        mandelSet[k % 2] = fillMandelbrot(DISPLAY_H, DISPLAY_W, p->xMin, p->xMax, p->yMin, p->yMax, MAX_ITER);

        k++;
    }
    return NULL;
}

int main(int argc, char *argv[])
{
    int maxFrames = -1;
    for (int i = 1; i < argc - 1; i++)
    {
        if (strcmp(argv[i], "--max-frames") == 0)
            maxFrames = atoi(argv[i + 1]);
    }

    // Initialize display
    yuvDisplayInit(0, DISPLAY_W, DISPLAY_H);

    // Cumulative time and steps
    double cumulativeTime = 0;
    unsigned int cumulativeSteps = 0;
    unsigned int totalFrames = 0;

    int timerRunning = 0;
    unsigned int segStepCount = 0;

    pthread_barrier_init(&barrier, NULL, 2);
    pthread_t workerThread;
    pthread_create(&workerThread, NULL, fillMandelbrotWorker, NULL);

    // worker calculates frame k
    // main thread displays frame k-1
    // and prepares frameParams[(k+1) % 2] for the worker's next tour
    int k = -1;
    while (1)
    {
        int newSegment = nextFrameParams(&frameParams[(k + 1) % 2]);
        newSegmentFlag[(k + 1) % 2] = newSegment;

        if (k >= 1)
        {
            unsigned int idx = (unsigned int)(k - 1) % 2;
            unsigned int *mandelbrot_set = mandelSet[idx];

            if (newSegmentFlag[idx])
            {
                if (timerRunning)
                {
                    unsigned int time = stopTiming(0);
                    double elapsedSeconds = time / 1000000.0;
                    cumulativeTime += elapsedSeconds;
                    cumulativeSteps += segStepCount;
                    double fps = segStepCount / elapsedSeconds;
                    double cumulativeFps = cumulativeSteps / cumulativeTime;
                    printf("FPS: %.2f (global: %.2f)\n", fps, cumulativeFps);
                }
                startTiming(0);
                timerRunning = 1;
                segStepCount = 0;
            }

            // Compute MD5
            MD5_Update(DISPLAY_H * DISPLAY_W * sizeof(unsigned int), mandelbrot_set);

            // Display mandelbrot
            unsigned char *yuv_image = mandelbrotToYUV(mandelbrot_set, DISPLAY_H, DISPLAY_W, MAX_ITER);
            free(mandelbrot_set);
            mandelSet[idx] = NULL;

            yuvDisplay(0, yuv_image, yuv_image + DISPLAY_H * DISPLAY_W, yuv_image + (unsigned int)(1.5 * DISPLAY_H * DISPLAY_W));
            free(yuv_image);

            segStepCount++;

            if (maxFrames > 0 && ++totalFrames >= maxFrames)
                stopThreads = 1;
        }

        pthread_barrier_wait(&barrier);
        k++;
        if (stopThreads)
            break;
    }

    // Flush FPS stats 
    if (timerRunning)
    {
        unsigned int time = stopTiming(0);
        double elapsedSeconds = time / 1000000.0;
        cumulativeTime += elapsedSeconds;
        cumulativeSteps += segStepCount;
        double fps = segStepCount / elapsedSeconds;
        double cumulativeFps = cumulativeSteps / cumulativeTime;
        printf("FPS: %.2f (global: %.2f)\n", fps, cumulativeFps);
    }

    pthread_join(workerThread, NULL);
    pthread_barrier_destroy(&barrier);

    // Free 
    if (mandelSet[0])
        free(mandelSet[0]);
    if (mandelSet[1])
        free(mandelSet[1]);

    // Finalize display
    yuvFinalize(0);

    return 0;
}
