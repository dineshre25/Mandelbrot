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
 * See md5.c for more information.
 */

#ifdef HAVE_OPENSSL
#include <openssl/md5.h>
#elif !defined(_MD5_H)
#define _MD5_H

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdbool.h>
#include <omp.h>

#define MD5_BLOCK_SZ 64// 64 is the input data block size of the MD5 algorithm in bytes
#define MD5_HASH_SZ 16 // 16 is the output hash size of the MD5 algorithm in bytes
#define OUTPUT_BUF_HASHES_SZ 32	// The number of hashes to store in the output buffer before writing to the file

/* Any 32-bit or wider unsigned integer data type will do */
typedef unsigned int MD5_u32plus;

typedef struct {
	MD5_u32plus lo, hi;
	MD5_u32plus a, b, c, d;
	unsigned char buffer[MD5_BLOCK_SZ];
	MD5_u32plus block[16];
} MD5_CTX;

typedef struct {
	FILE *fp;
	unsigned char outbuf[OUTPUT_BUF_HASHES_SZ * MD5_HASH_SZ]; // Buffer to store hashes before writing to the file
	MD5_u32plus outcount;	// Number of hashes currently stored in the output buffer
	//bool outbuf_full;
	omp_lock_t write_to_file;//0 if not writing to file, 1 if writing to file (semaphore)
} MD5_CTX_Buffer;


void MD5_Init(MD5_CTX *ctx);
void MD5_Update(MD5_CTX_Buffer *bctx, MD5_u32plus size, const void *data);
void MD5_Submit(MD5_CTX_Buffer *bctx, const unsigned char hash[MD5_HASH_SZ]);
bool MD5_Push_To_File(const unsigned char *buffer, MD5_u32plus size, FILE *fp);
void MD5_Final(MD5_CTX *ctx, unsigned char *result);



void MD5_Buffer_Init(MD5_CTX_Buffer *bctx);
bool MD5_Buffer_Close(MD5_CTX_Buffer *bctx);


#endif