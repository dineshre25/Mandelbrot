/*
 * This is an OpenSSL-compatible implementation of the RSA Data Security, Inc.
 * MD5 Message-Digest Algorithm (RFC 1321).
 *
 * Homepage:
 * http://openwall.info/wiki/people/solar/software/public-domain-source-code/md5
 *
 * Author:
 * Alexander Peslyak, better known as Solar Designer <solar at openwall.com>
 *
 * This software was written by Alexander Peslyak in 2001.  No copyright is
 * claimed, and the software is hereby placed in the public domain.
 * In case this attempt to disclaim copyright and place the software in the
 * public domain is deemed null and void, then the software is
 * Copyright (c) 2001 Alexander Peslyak and it is hereby released to the
 * general public under the following terms:
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted.
 *
 * There's ABSOLUTELY NO WARRANTY, express or implied.
 *
 * (This is a heavily cut-down "BSD license".)
 *
 * This differs from Colin Plumb's older public domain implementation in that
 * no exactly 32-bit integer data type is required (any 32-bit or wider
 * unsigned integer data type will do), there's no compile-time endianness
 * configuration, and the function prototypes match OpenSSL's.  No code from
 * Colin Plumb's implementation has been reused; this comment merely compares
 * the properties of the two independent implementations.
 *
 * The primary goals of this implementation are portability and ease of use.
 * It is meant to be fast, but not as fast as possible.  Some known
 * optimizations are not included to reduce source code size and avoid
 * compile-time configuration.
 */

#ifndef HAVE_OPENSSL


#include "md5.h"


//////////////////////////////////////////////////////MD5_CTX

/*
 * The basic MD5 functions.
 *
 * F and G are optimized compared to their RFC 1321 definitions for
 * architectures that lack an AND-NOT instruction, just like in Colin Plumb's
 * implementation.
 */
#define F(x, y, z)			((z) ^ ((x) & ((y) ^ (z))))
#define G(x, y, z)			((y) ^ ((z) & ((x) ^ (y))))
#define H(x, y, z)			(((x) ^ (y)) ^ (z))
#define H2(x, y, z)			((x) ^ ((y) ^ (z)))
#define I(x, y, z)			((y) ^ ((x) | ~(z)))

/*
 * The MD5 transformation for all four rounds.
 */
#define STEP(f, a, b, c, d, x, t, s) \
	(a) += f((b), (c), (d)) + (x)+(t); \
	(a) = (((a) << (s)) | (((a)& 0xffffffff) >> (32 - (s)))); \
	(a) += (b);

/*
 * SET reads 4 input bytes in little-endian byte order and stores them in a
 * properly aligned word in host byte order.
 *
 * The check for little-endian architectures that tolerate unaligned memory
 * accesses is just an optimization.  Nothing will break if it fails to detect
 * a suitable architecture.
 *
 * Unfortunately, this optimization may be a C strict aliasing rules violation
 * if the caller's data buffer has effective type that cannot be aliased by
 * MD5_u32plus.  In practice, this problem may occur if these MD5 routines are
 * inlined into a calling function, or with future and dangerously advanced
 * link-time optimizations.  For the time being, keeping these MD5 routines in
 * their own translation unit avoids the problem.
 */
#if defined(__i386__) || defined(__x86_64__) || defined(__vax__)
#define SET(n) \
	(*(MD5_u32plus *)&ptr[(n) * 4])
#define GET(n) \
	SET(n)
#else
#define SET(n) \
	(ctx->block[(n)] = \
	(MD5_u32plus)ptr[(n)* 4] | \
	((MD5_u32plus)ptr[(n)* 4 + 1] << 8) | \
	((MD5_u32plus)ptr[(n)* 4 + 2] << 16) | \
	((MD5_u32plus)ptr[(n)* 4 + 3] << 24))
#define GET(n) \
	(ctx->block[(n)])
#endif

/*
 * This processes one or more 64-byte data blocks, but does NOT update the bit
 * counters.  There are no alignment requirements.
 */
static const void *body(MD5_CTX *ctx, const void *data, unsigned long size)
{
	const unsigned char *ptr;

	MD5_u32plus letters[4];
	MD5_u32plus letters_saved[4];
	//MD5_u32plus a, b, c, d;
	//MD5_u32plus saved_a, saved_b, saved_c, saved_d;

	ptr = (const unsigned char *)data;

	letters[0] = ctx->a;
	letters[1] = ctx->b;
	letters[2] = ctx->c;
	letters[3] = ctx->d;

	static long long int F_hash[16]={0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
		0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821};
	static long long int G_hash[16]={0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
		0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a};
	static long long int H_hash[16]={0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
		0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665};
	static long long int I_hash[16]={0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
		0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};

	static char numbers[4]={7, 12, 17, 22};
	static char numbers2[4]={5, 9, 14, 20};
	static char numbers3[4]={4, 11, 16, 23};
	static char numbers4[4]={6, 10, 15, 21};

	do {
		letters_saved[0] = letters[0];
		letters_saved[1] = letters[1];
		letters_saved[2] = letters[2];
		letters_saved[3] = letters[3];

		/* Round 1 */
		for (unsigned char i=0 ; i<16 ; i++){
			//printf("STEP(F, letters[%i], letters[%i], letters[%i], letters[%i], SET(%i), F_hash[%i], numbers[%i]);\n", (16-i)%4, (16-i+1)%4, (16-i+2)%4, (16-i+3)%4, i, i, i%4);
			//printf("STEP(F, letters[%i], letters[%i], letters[%i], letters[%i], SET(%i), %llx, %i);\n", (16-i)%4, (16-i+1)%4, (16-i+2)%4, (16-i+3)%4, i, F_hash[i], numbers[i%4]);
			STEP(F, letters[(16-i)%4], letters[(16-i+1)%4], letters[(16-i+2)%4], letters[(16-i+3)%4], SET(i), F_hash[i], numbers[i%4]);
		}

		/* Round 2 */
		//#pragma omp parallel for static(2)//schedule(guided)// private(j)
		for (unsigned char j=0 ; j<16 ; j++){
			//printf("STEP(G, letters[%i], letters[%i], letters[%i], letters[%i], GET(%i), G_hash[%i], numbers2[%i]);\n", (16-j)%4, (16-j+1)%4, (16-j+2)%4, (16-j+3)%4, (1+5*j)%16, j, j%4);
			//printf("STEP(G, letters[%i], letters[%i], letters[%i], letters[%i], GET(%i), %llx, %i);\n", (16-j)%4, (16-j+1)%4, (16-j+2)%4, (16-j+3)%4, (1+5*j)%16, j, G_hash[j], numbers2[j%4]);
			STEP(G, letters[(16-j)%4], letters[(16-j+1)%4], letters[(16-j+2)%4], letters[(16-j+3)%4], GET((1+5*j)%16), G_hash[j], numbers2[j%4]);
		}

		/* Round 3 */
		//#pragma omp parallel for schedule(guided)// private(k)
		for (unsigned char k=0 ; k<8 ; k++){
			//printf("STEP(H, letters[%i], letters[%i], letters[%i], letters[%i], GET(%i), H_hash[%i], numbers3[%i]);\n", (2*k)%4, (2*k+1)%4, (2*k+2)%4, (2*k+3)%4, ((k+1)*22-1)%16, 2*k, (2*k)%4);
			//printf("STEP(H2, letters[%i], letters[%i], letters[%i], letters[%i], GET(%i), H_hash[%i], numbers3[%i]);\n", (2*k+3)%4, (2*k)%4, (2*k+1)%4, (2*k+2)%4, ((k+4)*22)%16, 2*k+1, (2*k+1)%4);
			STEP(H, letters[(2*k)%4], letters[(2*k+1)%4], letters[(2*k+2)%4], letters[(2*k+3)%4], GET(((k+1)*22-1)%16), H_hash[2*k], numbers3[(2*k)%4]);
			STEP(H2, letters[(2*k+3)%4], letters[(2*k)%4], letters[(2*k+1)%4], letters[(2*k+2)%4], GET(((k+4)*22)%16), H_hash[2*k+1], numbers3[(2*k+1)%4]);
		}
		
		/* Round 4 */
		//#pragma omp parallel for schedule(guided)// private(l)
		for (unsigned char l=0 ; l<8 ; l++){
			//printf("STEP(I, letters[%i], letters[%i], letters[%i], letters[%i], GET(%i), I_hash[%i], numbers4[%i]);\n", (16-2*l)%4, (16-2*l+1)%4, (16-2*l+2)%4, (16-2*l+3)%4, ((7*2*l)%16), 2*l, (2*l)%4);
			//printf("STEP(I, letters[%i], letters[%i], letters[%i], letters[%i], GET(%i), I_hash[%i], numbers4[%i]);\n", (16-2*l+3)%4, (16-2*l)%4, (16-2*l+1)%4, (16-2*l+2)%4, ((7*(2*l+1))%16), 2*l+1, (2*l+1)%4);
			STEP(I, letters[(16-2*l)%4], letters[(16-2*l+1)%4], letters[(16-2*l+2)%4], letters[(16-2*l+3)%4], GET((7*2*l)%16), I_hash[2*l], numbers4[(2*l)%4]);
			STEP(I, letters[(16-2*l+3)%4], letters[(16-2*l)%4], letters[(16-2*l+1)%4], letters[(16-2*l+2)%4], GET((7*(2*l+1))%16), I_hash[2*l+1], numbers4[(2*l+1)%4]);
		}

		letters[0] += letters_saved[0];
		letters[1] += letters_saved[1];
		letters[2] += letters_saved[2];
		letters[3] += letters_saved[3];

		ptr += MD5_BLOCK_SZ;
	} while (size -= MD5_BLOCK_SZ);

	ctx->a = letters[0];
	ctx->b = letters[1];
	ctx->c = letters[2];
	ctx->d = letters[3];

	return ptr;
}

void MD5_Init(MD5_CTX *ctx)
{
	ctx->a = 0x67452301;
	ctx->b = 0xefcdab89;
	ctx->c = 0x98badcfe;
	ctx->d = 0x10325476;

	ctx->lo = 0;
	ctx->hi = 0;
}

// Write 32-bit value to byte array in little-endian order
#define OUTPUT(dst, src) \
	(dst)[0] = (unsigned char)(src); \
	(dst)[1] = (unsigned char)((src) >> 8); \
	(dst)[2] = (unsigned char)((src) >> 16); \
	(dst)[3] = (unsigned char)((src) >> 24);


void MD5_Final(MD5_CTX *ctx, unsigned char *result)
{
	unsigned long used, available;

	used = ctx->lo & 0x3f;

	ctx->buffer[used++] = 0x80;

	available = MD5_BLOCK_SZ - used;

	if (available < 8) {
		memset(&ctx->buffer[used], 0, available);
		body(ctx, ctx->buffer, MD5_BLOCK_SZ);
		used = 0;
		available = MD5_BLOCK_SZ;
	}

	memset(&ctx->buffer[used], 0, available - 8);

	ctx->lo <<= 3;
	OUTPUT(&ctx->buffer[56], ctx->lo);
	OUTPUT(&ctx->buffer[60], ctx->hi);

	body(ctx, ctx->buffer, MD5_BLOCK_SZ);

	OUTPUT(&result[0], ctx->a);
	OUTPUT(&result[4], ctx->b);
	OUTPUT(&result[8], ctx->c);
	OUTPUT(&result[12], ctx->d);

	memset(&ctx->buffer, 0, sizeof(ctx->buffer));
}

//size is the size of the image in bytes, data is the pointer to the image data
void MD5_Update(MD5_CTX_Buffer *bctx, MD5_u32plus size, const void *data)
{
	MD5_CTX ctx;
	unsigned char hash[16];
	MD5_u32plus saved_lo;
	MD5_u32plus used, available;

	MD5_Init(&ctx);

	saved_lo = ctx.lo;
	if ((ctx.lo = (saved_lo + size) & 0x1fffffff) < saved_lo)
		ctx.hi++;
	ctx.hi += size >> 29;

	used = saved_lo & 0x3f;

	if (used) {
		available = MD5_BLOCK_SZ - used;

		if (size < available) {
			memcpy(&ctx.buffer[used], data, size);
			return;
		}

		memcpy(&ctx.buffer[used], data, available);
		data = (const unsigned char *)data + available;
		size -= available;
		body(&ctx, ctx.buffer, MD5_BLOCK_SZ);
	}

	if (size >= MD5_BLOCK_SZ) {
		data = body(&ctx, data, size & ~(unsigned long)0x3f);
		size &= 0x3f;
	}

	memcpy(ctx.buffer, data, size);

	MD5_Final(&ctx, hash);// Finalize the hash

	MD5_Submit(bctx, hash);// Submit the hash to the file
}

void MD5_Submit(MD5_CTX_Buffer *bctx, const unsigned char hash[MD5_HASH_SZ])
{
	// Lock the buffer
	omp_set_lock(&bctx->write_to_file);

	// Copy the hash to the output buffer
	memcpy(&bctx->outbuf[bctx->outcount * MD5_HASH_SZ], hash, MD5_HASH_SZ);
	bctx->outcount++;

	// If the output buffer is full, write it to the file
	if (bctx->outcount >= OUTPUT_BUF_HASHES_SZ) {
		MD5_Push_To_File(bctx->outbuf, bctx->outcount * MD5_HASH_SZ, bctx->fp);
		bctx->outcount = 0;
	}

	omp_unset_lock(&bctx->write_to_file);
}

// size in Bytes
bool MD5_Push_To_File(const unsigned char *buffer, MD5_u32plus size, FILE *fp)
{
    static int frameIndex = 0;
    unsigned int n = size / MD5_HASH_SZ;      // number of hashes
    for (unsigned int i = 0; i < n; i++) {
        fprintf(fp, "MD5 %3d: ", frameIndex++);
        for (int j = MD5_HASH_SZ - 1; j >= 0; j--)
            fprintf(fp, "%02x", (unsigned char)buffer[i * MD5_HASH_SZ + j]);
        fprintf(fp, "\n");
    }
    fflush(fp);
    return true;
}


//////////////////////////////////////////////////////MD5_CTX_Buffer

void MD5_Buffer_Init(MD5_CTX_Buffer *bctx)
{
	omp_init_lock(&bctx->write_to_file);
	bctx->outcount = 0;

	// Open the file
	if ((bctx->fp = fopen("md5.txt", "w")) == (FILE*)NULL){
		printf("MD5 fopen error.\n");
		exit(1);
	}
}

bool MD5_Buffer_Close(MD5_CTX_Buffer *bctx)
{
	// Lock the buffer
    omp_set_lock(&bctx->write_to_file);
	if (bctx->outcount > 0) {
        MD5_Push_To_File(bctx->outbuf, bctx->outcount*MD5_HASH_SZ, bctx->fp);
    }
	// Erase the buffer for security reasons
	bctx->outcount = 0;
	memset(&bctx->outbuf, 0, sizeof(bctx->outbuf));

	// Close the file
	if (bctx->fp!=NULL) {
		fflush(bctx->fp);
		fclose(bctx->fp);
		bctx->fp = NULL;
	}

    omp_unset_lock(&bctx->write_to_file);
	omp_destroy_lock(&bctx->write_to_file);
	return true;
}


#endif