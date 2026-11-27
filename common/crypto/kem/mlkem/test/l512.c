/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * miniPhi - RTOS                                                          *
 * Copyright (C) 2026  Michael VERGOZ                                      *
 *                                                                         *
 * This program is free software; you can redistribute it and/or modify    *
 * it under the terms of the GNU General Public License as published by    *
 * the Free Software Foundation; either version 3 of the License, or       *
 * (at your option) any later version.                                     *
 *                                                                         *
 * This program is distributed in the hope that it will be useful,         *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of          *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the           *
 * GNU General Public License for more details.                            *
 *                                                                         *
 * You should have received a copy of the GNU General Public License       *
 * along with this program; if not, write to the Free Software Foundation, *
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301  USA       *
 *                                                                         *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* Host vectors. Not linked into the firmware. ML-KEM-512. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_RNG
#define SUPPORT_COMMON_CRYPTO_KEM_MLKEM
#ifndef MP_CRYPTO_MLKEM_LEVEL
#define MP_CRYPTO_MLKEM_LEVEL 512
#endif
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/ct.h>
#include <crypto/mlkem.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../hash/shake/shake.c"
#include "../../../lock/lock.c"
#include "../../../ct/ct.c"
#include "../mlkem.c"

static int test_mlkem_rng_fail;
static uint8_t test_mlkem_rng_out[32];

mp_ret_t mp_crypto_rng_bytes(void *out, unsigned int size) {
	FILE *f;
	size_t n;

	if(test_mlkem_rng_fail || !out || !size)
		return(FALSE);
	f = fopen("/dev/urandom", "rb");
	if(!f)
		return(FALSE);
	n = fread(out, 1, size, f);
	fclose(f);
	if(n != size)
		return(FALSE);
	if(size == sizeof(test_mlkem_rng_out))
		memcpy(test_mlkem_rng_out, out, sizeof(test_mlkem_rng_out));
	return(TRUE);
}

#include "kat.inc"
