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
#ifdef __AVX2__
#include <immintrin.h>   // AVX2 intrinsics
#endif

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

#ifdef __AVX2__
// Computes one row, 4 pixels at a time
static void mandelbrotRow(unsigned int *out, const double *xs, unsigned int width,
                          double y, unsigned int max_iter)
{
    // Constants: the same value copied into the 4 lanes
    const __m256d vy    = _mm256_set1_pd(y);
    const __m256d vy2   = _mm256_mul_pd(vy, vy);                       // y * y
    const __m256d quart = _mm256_set1_pd(0.25);
    const __m256d vq    = _mm256_mul_pd(quart, vy2);                   // 0.25 * y2
    const __m256d one   = _mm256_set1_pd(1.0);
    const __m256d bulb  = _mm256_set1_pd(0.0625);
    const __m256d four  = _mm256_set1_pd(4.0);
    const __m256d zero  = _mm256_setzero_pd();
    const __m256d ones  = _mm256_castsi256_pd(_mm256_set1_epi64x(-1)); // all bits at 1
    const __m256i vmax  = _mm256_set1_epi64x(max_iter);

    unsigned int i = 0;
    for (; i + 4 <= width; i += 4)
    {
        // Load 4 x values (4 neighbouring pixels of the row)
        __m256d x = _mm256_loadu_pd(&xs[i]);

        // Cardioid / period-2 bulb test (same operations as the scalar version)
        __m256d xm   = _mm256_sub_pd(x, quart);
        __m256d q    = _mm256_add_pd(_mm256_mul_pd(xm, xm), vy2);
        __m256d card = _mm256_cmp_pd(_mm256_mul_pd(q, _mm256_add_pd(q, xm)), vq, _CMP_LT_OQ);
        __m256d xp   = _mm256_add_pd(x, one);
        __m256d bul  = _mm256_cmp_pd(_mm256_add_pd(_mm256_mul_pd(xp, xp), vy2), bulb, _CMP_LT_OQ);
        __m256d inside = _mm256_or_pd(card, bul);

        // Lanes inside the shortcut zones: already finished, count = max_iter
        __m256d active = _mm256_andnot_pd(inside, ones);                      // not inside -> still computing
        __m256i count  = _mm256_and_si256(_mm256_castpd_si256(inside), vmax); // max_iter if inside, else 0

        __m256d zr = zero, zi = zero, zr2 = zero, zi2 = zero;

        for (unsigned int it = 0; it < max_iter; it++)
        {
            // while ((zr2 + zi2) <= 4.0): a lane that fails stays off
            __m256d s = _mm256_add_pd(zr2, zi2);
            active = _mm256_and_pd(active, _mm256_cmp_pd(s, four, _CMP_LE_OQ));

            // Everyone is done -> leave
            if (_mm256_movemask_pd(active) == 0)
                break;

            // iter++ only for active lanes (active is -1 in those lanes)
            count = _mm256_sub_epi64(count, _mm256_castpd_si256(active));

            // zi = (zr + zr) * zi + y;
            // zr = zr2 - zi2 + x;
            zi  = _mm256_add_pd(_mm256_mul_pd(_mm256_add_pd(zr, zr), zi), vy);
            zr  = _mm256_add_pd(_mm256_sub_pd(zr2, zi2), x);
            zr2 = _mm256_mul_pd(zr, zr);
            zi2 = _mm256_mul_pd(zi, zi);
        }

        // Copy the 4 counters to the output
        long long tmp[4];
        _mm256_storeu_si256((__m256i *)tmp, count);
        for (int k = 0; k < 4; k++)
            out[i + k] = (unsigned int)tmp[k];
    }

    // Leftover pixels if width is not a multiple of 4 (not the case for 1024)
    for (; i < width; i++)
        out[i] = mandelbrot(xs[i], y, max_iter);
}
#endif

void fillMandelbrot(unsigned int *mandelbrot_set, unsigned int width, unsigned int height, double x_min, double x_max, double y_min, double y_max, unsigned int max_iter)
{
    // Check that the precision of the complex number is sufficient for the given range
    if (x_min + (x_max - x_min) * 1.0 / (width - 1) == x_min || y_min + (y_max - y_min) * 1.0 / (height - 1) == y_min)
    {
        fprintf(stderr, "Range is too small for sufficient precision\n");
        return;
    }

    double x_coords[width];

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

#ifdef __AVX2__
        mandelbrotRow(&mandelbrot_set[j * width], x_coords, width, y, max_iter);
#else
        for (unsigned int i = 0; i < width; i++)
        {
            mandelbrot_set[j * width + i] = mandelbrot(x_coords[i], y, max_iter);
        }
#endif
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