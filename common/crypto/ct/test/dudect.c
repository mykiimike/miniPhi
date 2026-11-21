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

/* Host timing-leak run of the CT primitives and the software AES, with memcmp as the control
 * that must be flagged. Statistical and machine dependent, so it is not in
 * the test list: run it with make dudect. See dudect.h for what a result
 * means. Not linked into the firmware. */

#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_CIPHER_AES
#define MP_CRYPTO_AES_BITS 256
#include <mp.h>
#include <crypto/ct.h>
#include <crypto/aes.h>
#include "dudect.h"
#include "../ct.c"

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include "../../cipher/aes/aes.c"

#define CMP 64

static const uint8_t fixed[CMP];
static volatile uint32_t sink;

/* class 0: equal to the reference; class 1: differs at a random byte */
static void _prep_cmp(uint8_t *in, int cls) {
	memset(in, 0, CMP);
	if(cls)
		in[dudect_rand() % CMP] = 1;
}

static void _run_memcmp(const uint8_t *in) {
	sink = (uint32_t)memcmp(in, fixed, CMP);
}

static void _run_memneq(const uint8_t *in) {
	sink = mp_ct_memneq(in, fixed, CMP);
}

/* class 0: small operands, where the M3 UMULL ends early; class 1: random */
static void _prep_mul(uint8_t *in, int cls) {
	if(cls)
		dudect_fill(in, 8);
	else {
		memset(in, 0, 8);
		in[0] = (uint8_t)dudect_rand();
		in[4] = (uint8_t)dudect_rand();
	}
}

static void _run_mul(const uint8_t *in) {
	uint32_t a, b;

	memcpy(&a, in, 4);
	memcpy(&b, in + 4, 4);
	sink = (uint32_t)(mp_ct_mul(a, b) >> 17);
}

static void _run_select(const uint8_t *in) {
	sink = mp_ct_select(mp_ct_mask(mp_ct_is_zero(in[0])), 0x1234u, 0x5678u);
}

static void _prep_bit(uint8_t *in, int cls) {
	in[0] = cls ? (uint8_t)(1 + dudect_rand() % 255) : 0;
}

static mp_crypto_aes_t aes;

/* class 0: the all-zero block; class 1: random blocks, one fixed key */
static void _prep_block(uint8_t *in, int cls) {
	if(cls)
		dudect_fill(in, 16);
	else
		memset(in, 0, 16);
}

static void _run_aes(const uint8_t *in) {
	uint8_t out[16];

	mp_crypto_aes_update_block(&aes, in, 16, out);
	sink = out[0];
}

static void _run_aes_inv(const uint8_t *in) {
	uint8_t out[16];

	mp_crypto_aes_update_block_inv(&aes, in, 16, out);
	sink = out[0];
}

int main(int argc, char **argv) {
	static const dudect_target_t targets[] = {
		{ "memcmp", CMP, _prep_cmp, _run_memcmp, 1 },
		{ "mp_ct_memneq", CMP, _prep_cmp, _run_memneq, 0 },
		{ "mp_ct_mul", 8, _prep_mul, _run_mul, 0 },
		{ "mp_ct_select", 1, _prep_bit, _run_select, 0 },
		{ "aes-128 encrypt", 16, _prep_block, _run_aes, 0 },
		{ "aes-128 decrypt", 16, _prep_block, _run_aes_inv, 0 },
	};
	uint8_t key[16];
	unsigned int i;
	unsigned int rounds = argc > 1 ? (unsigned int)atoi(argv[1]) : 40;

	for(i = 0; i < sizeof(key); i++)
		key[i] = (uint8_t)(7 * i + 1);
	mp_crypto_aes_init(&aes, key, sizeof(key));

	return(dudect_run(targets, sizeof(targets) / sizeof(targets[0]), rounds, 100000) ? 1 : 0);
}
