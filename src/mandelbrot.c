/**
 * @file mandelbrot.c
 * @brief Implementation of the mandelbrot application.
 * @author K. Desnos
 * @date 2026.09.15
 */

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <omp.h>

#include "mandelbrot.h"

const unsigned char *YUV_IN_COLOR = (const unsigned char[]){0, 128, 128};   // YUV representation of black
const unsigned char *YUV_MIN_COLOR = (const unsigned char[]){22, 228, 111}; // YUV representation of black
const unsigned char *YUV_MAX_COLOR = (const unsigned char[]){72, 84, 255};  // YUV representation of Red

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

/**
 * @brief Precomputed Y, U, and V color lookup tables 
 */
static unsigned char lut_y[MAX_ITER + 1];
static unsigned char lut_u[MAX_ITER + 1];
static unsigned char lut_v[MAX_ITER + 1];

void initMandelbrotLUT(unsigned int max_iter)
{
    for (unsigned int i = 0; i < max_iter; i++)
    {
        double t = sqrt((double)i / max_iter);
        lut_y[i] = (unsigned char)((1 - t) * YUV_MIN_COLOR[0] + t * YUV_MAX_COLOR[0]);
        lut_u[i] = (unsigned char)((1 - t) * YUV_MIN_COLOR[1] + t * YUV_MAX_COLOR[1]);
        lut_v[i] = (unsigned char)((1 - t) * YUV_MIN_COLOR[2] + t * YUV_MAX_COLOR[2]);
    }
    lut_y[max_iter] = YUV_IN_COLOR[0];
    lut_u[max_iter] = YUV_IN_COLOR[1];
    lut_v[max_iter] = YUV_IN_COLOR[2];
}

unsigned int mandelbrot(double x, double y, unsigned int max_iter)
{
    // Skips cardioid & period-2 bulb
    double xm = x - 0.25;
    double y2 = y * y;
    double q = xm * xm + y2;
    if (q * (q + xm) < 0.25 * y2 || (x + 1.0) * (x + 1.0) + y2 < 0.0625)
    {
        return max_iter;
    }
    
    double zr = 0.0;
    double zi = 0.0;
    unsigned int iter = 0;
    double zr2 = 0.0;
    double zi2 = 0.0;
  
    while ((zr2 + zi2) <= 4.0 && iter < max_iter)
    {
        // z = z * z + c;
        zi = (zr + zr) * zi + y;
        zr = zr2 - zi2 + x;
        zr2 = zr * zr;
        zi2 = zi * zi;

        iter++;
    }

    return iter;
}

void fillMandelbrot(unsigned int *mandelbrot_set, unsigned int width, unsigned int height, double x_min, double x_max, double y_min, double y_max, unsigned int max_iter)
{
    // Check that the precision of the complex number is sufficient for the given range
    if (x_min + (x_max - x_min) * 1.0 / (width - 1) == x_min || y_min + (y_max - y_min) * 1.0 / (height - 1) == y_min)
    {
        fprintf(stderr, "Range is too small for sufficient precision\n");
        return;
    }

    double x_coords[width];

    // Precompute x once per frame (shared read-only across OpenMP threads)
    //#pragma omp parallel for schedule(guided, 2)
    for (unsigned int i = 0; i < width; i++)
    {
        x_coords[i] = x_min + (x_max - x_min) * i / (width - 1);
    }

    // Fill the Mandelbrot set array
    #pragma omp parallel for schedule(dynamic, 2)
    for (unsigned int j = 0; j < height; j++)
    {
        // printf("Thread : %d / %d\n", omp_get_thread_num(), omp_get_num_threads());

        double y = y_min + (y_max - y_min) * j / (height - 1);

        for (unsigned int i = 0; i < width; i++)
        {
            //double x = x_min + (x_max - x_min) * i / (width - 1);
            // complex double c = x + y * I;
            mandelbrot_set[j * width + i] = mandelbrot(x_coords[i], y, max_iter);
        }
    }
}

void mandelbrotToYUV(unsigned int *mandelbrot_set, unsigned char *yuv_image, unsigned int width, unsigned int height)
{

    // Create separate pointers for Y, U, and V components
    unsigned char *y = yuv_image;
    unsigned char *u = yuv_image + width * height;
    unsigned char *v = yuv_image + (unsigned int)(1.5 * width * height);

    #pragma omp parallel for schedule(static)
    // Fill the YUV image based on the Mandelbrot set values
    // Scan the pixels in 2x2 blocks to compute U and V values
    for (unsigned int j = 0; j < height; j += 2)
    {
        for (unsigned int i = 0; i < width; i += 2)
        {
            unsigned int u_val = 0;
            unsigned int v_val = 0;

            // Process each pixel in the 2x2 block
            // Accumulate U and V values for the 2x2 block

            // Pixel(0,0)
            unsigned int idx = j * width + i;
            unsigned int iter = mandelbrot_set[idx];
            y[idx] = lut_y[iter];
            u_val += lut_u[iter];
            v_val += lut_v[iter];

            // Pixel(0,1)
            idx = j * width + (i + 1);
            iter = mandelbrot_set[idx];
            y[idx] = lut_y[iter];
            u_val += lut_u[iter];
            v_val += lut_v[iter];

            // Pixel(1,0)
            idx = (j + 1) * width + i;
            iter = mandelbrot_set[idx];
            y[idx] = lut_y[iter];
            u_val += lut_u[iter];
            v_val += lut_v[iter];

            // Pixel(1,1)
            idx = (j + 1) * width + (i + 1);
            iter = mandelbrot_set[idx];
            y[idx] = lut_y[iter];
            u_val += lut_u[iter];
            v_val += lut_v[iter];

            // Average the U and V values for the 2x2 block
            u[(j / 2) * (width / 2) + (i / 2)] = u_val / 4;
            v[(j / 2) * (width / 2) + (i / 2)] = v_val / 4;
        }
    }
}