/**
 * @file mandelbrot.c
 * @brief Implementation of the mandelbrot application.
 * @author K. Desnos
 * @date 2026.09.15
 */

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <ti/runtime/openmp/omp.h>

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
 * @brief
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

void fillMandelbrot(unsigned int * restrict mandelbrot_set,
                    unsigned char * restrict yuv_image,
                    const double * restrict x_coords,
                    unsigned int width, unsigned int height,
                    double y_min, double y_max,
                    unsigned int max_iter,
                    int *next_row)
{
    unsigned char * restrict y_plane = yuv_image;
    unsigned char * restrict u_plane = yuv_image + width * height;
    unsigned char * restrict v_plane = yuv_image + (unsigned int)(1.5 * width * height);
    const unsigned int half_w = width >> 1;
    const int chunk = 4; // Even chunk (2 row-pairs per grab) for YUV 4:2:0

    while (1)
    {
        int j_start;
        #pragma omp critical(row_grab)
        {
            j_start = *next_row;
            *next_row += chunk;
        }

        if (j_start >= (int)height)
            break;

        int j_end = j_start + chunk;
        if (j_end > (int)height)
            j_end = (int)height;

        // Compute 2 rows, then immediately convert to YUV while hot in L1 cache
        for (int j = j_start; j < j_end; j += 2)
        {
            const double y0 = y_min + (y_max - y_min) * j / (height - 1);
            const double y1 = y_min + (y_max - y_min) * (j + 1) / (height - 1);

            const unsigned int row0 = (unsigned int)j * width;
            const unsigned int row1 = row0 + width;

            unsigned int * restrict m0 = mandelbrot_set + row0;
            unsigned int * restrict m1 = mandelbrot_set + row1;

            for (unsigned int i = 0; i < width; i++)
                m0[i] = mandelbrot(x_coords[i], y0, max_iter);

            for (unsigned int i = 0; i < width; i++)
                m1[i] = mandelbrot(x_coords[i], y1, max_iter);

            unsigned char * restrict yp0 = y_plane + row0;
            unsigned char * restrict yp1 = y_plane + row1;
            unsigned char * restrict u_row = u_plane + ((unsigned int)j >> 1) * half_w;
            unsigned char * restrict v_row = v_plane + ((unsigned int)j >> 1) * half_w;

            for (unsigned int i = 0; i < width; i += 2)
            {
                const unsigned int it00 = m0[i];
                const unsigned int it01 = m0[i + 1];
                const unsigned int it10 = m1[i];
                const unsigned int it11 = m1[i + 1];

                yp0[i]     = lut_y[it00];
                yp0[i + 1] = lut_y[it01];
                yp1[i]     = lut_y[it10];
                yp1[i + 1] = lut_y[it11];

                const unsigned int bi = i >> 1;
                u_row[bi] = (unsigned char)((lut_u[it00] + lut_u[it01] + lut_u[it10] + lut_u[it11]) >> 2);
                v_row[bi] = (unsigned char)((lut_v[it00] + lut_v[it01] + lut_v[it10] + lut_v[it11]) >> 2);
            }
        }
    }
}

void mandelbrotToYUV(unsigned int *mandelbrot_set, unsigned char *yuv_image, unsigned int width, unsigned int height)
{

    // Create separate pointers for Y, U, and V components
    unsigned char *y = yuv_image;
    unsigned char *u = yuv_image + width * height;
    unsigned char *v = yuv_image + (unsigned int)(1.5 * width * height);

    //#pragma omp parallel for schedule(static)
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