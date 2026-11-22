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

/* Host vectors. Not linked into the firmware.
 * AES is one block per call, not a stream. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER_AES
#define SUPPORT_COMMON_CRYPTO_CT
#define MP_CRYPTO_AES_BITS 256
#include <mp.h>
#include <crypto/aes.h>
#include <crypto/ct.h>
#include <hostcrypto.h>
#include "vectors_ref.h"

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../aes.c"

/* Table AES, differential oracle only. Not part of the firmware. */
static const uint8_t ref_sbox[256] = {
	0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
	0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
	0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
	0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
	0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
	0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
	0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
	0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
	0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
	0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
	0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
	0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
	0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
	0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
	0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
	0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16,
};

static const uint8_t ref_inv[256] = {
	0x52,0x09,0x6a,0xd5,0x30,0x36,0xa5,0x38,0xbf,0x40,0xa3,0x9e,0x81,0xf3,0xd7,0xfb,
	0x7c,0xe3,0x39,0x82,0x9b,0x2f,0xff,0x87,0x34,0x8e,0x43,0x44,0xc4,0xde,0xe9,0xcb,
	0x54,0x7b,0x94,0x32,0xa6,0xc2,0x23,0x3d,0xee,0x4c,0x95,0x0b,0x42,0xfa,0xc3,0x4e,
	0x08,0x2e,0xa1,0x66,0x28,0xd9,0x24,0xb2,0x76,0x5b,0xa2,0x49,0x6d,0x8b,0xd1,0x25,
	0x72,0xf8,0xf6,0x64,0x86,0x68,0x98,0x16,0xd4,0xa4,0x5c,0xcc,0x5d,0x65,0xb6,0x92,
	0x6c,0x70,0x48,0x50,0xfd,0xed,0xb9,0xda,0x5e,0x15,0x46,0x57,0xa7,0x8d,0x9d,0x84,
	0x90,0xd8,0xab,0x00,0x8c,0xbc,0xd3,0x0a,0xf7,0xe4,0x58,0x05,0xb8,0xb3,0x45,0x06,
	0xd0,0x2c,0x1e,0x8f,0xca,0x3f,0x0f,0x02,0xc1,0xaf,0xbd,0x03,0x01,0x13,0x8a,0x6b,
	0x3a,0x91,0x11,0x41,0x4f,0x67,0xdc,0xea,0x97,0xf2,0xcf,0xce,0xf0,0xb4,0xe6,0x73,
	0x96,0xac,0x74,0x22,0xe7,0xad,0x35,0x85,0xe2,0xf9,0x37,0xe8,0x1c,0x75,0xdf,0x6e,
	0x47,0xf1,0x1a,0x71,0x1d,0x29,0xc5,0x89,0x6f,0xb7,0x62,0x0e,0xaa,0x18,0xbe,0x1b,
	0xfc,0x56,0x3e,0x4b,0xc6,0xd2,0x79,0x20,0x9a,0xdb,0xc0,0xfe,0x78,0xcd,0x5a,0xf4,
	0x1f,0xdd,0xa8,0x33,0x88,0x07,0xc7,0x31,0xb1,0x12,0x10,0x59,0x27,0x80,0xec,0x5f,
	0x60,0x51,0x7f,0xa9,0x19,0xb5,0x4a,0x0d,0x2d,0xe5,0x7a,0x9f,0x93,0xc9,0x9c,0xef,
	0xa0,0xe0,0x3b,0x4d,0xae,0x2a,0xf5,0xb0,0xc8,0xeb,0xbb,0x3c,0x83,0x53,0x99,0x61,
	0x17,0x2b,0x04,0x7e,0xba,0x77,0xd6,0x26,0xe1,0x69,0x14,0x63,0x55,0x21,0x0c,0x7d,
};

static uint8_t ref_xtime(uint8_t x) {
	return((uint8_t)((x << 1) ^ (((x >> 7) & 1u) * 0x1bu)));
}

static uint8_t ref_gmul(uint8_t a, uint8_t b) {
	uint8_t r = 0;
	unsigned int i;

	for(i = 0; i < 8; i++) {
		if((b >> i) & 1u)
			r ^= a;
		a = ref_xtime(a);
	}
	return(r);
}

static uint32_t ref_sub(uint32_t w) {
	return(((uint32_t)ref_sbox[(w >> 24) & 0xff] << 24)
		| ((uint32_t)ref_sbox[(w >> 16) & 0xff] << 16)
		| ((uint32_t)ref_sbox[(w >> 8) & 0xff] << 8)
		| (uint32_t)ref_sbox[w & 0xff]);
}

static void ref_expand(uint32_t *w, const uint8_t *key, unsigned int keylen) {
	unsigned int nk = keylen / 4u;
	unsigned int nr = nk + 6u;
	unsigned int total = 4u * (nr + 1u);
	unsigned int i;
	uint32_t rc = 1;

	for(i = 0; i < nk; i++)
		w[i] = ((uint32_t)key[4 * i] << 24) | ((uint32_t)key[4 * i + 1] << 16)
			| ((uint32_t)key[4 * i + 2] << 8) | (uint32_t)key[4 * i + 3];
	for(i = nk; i < total; i++) {
		uint32_t t = w[i - 1u];

		if((i % nk) == 0) {
			t = (t << 8) | (t >> 24);
			t = ref_sub(t) ^ (rc << 24);
			rc = ref_xtime((uint8_t)rc);
		}
		else if(nk > 6 && (i % nk) == 4)
			t = ref_sub(t);
		w[i] = w[i - nk] ^ t;
	}
}

static void ref_add(uint8_t *s, const uint32_t *rk) {
	unsigned int c;

	for(c = 0; c < 4; c++) {
		uint32_t k = rk[c];

		s[c * 4] ^= (uint8_t)(k >> 24);
		s[c * 4 + 1] ^= (uint8_t)(k >> 16);
		s[c * 4 + 2] ^= (uint8_t)(k >> 8);
		s[c * 4 + 3] ^= (uint8_t)k;
	}
}

static void ref_enc(const uint32_t *w, unsigned int nr, const uint8_t *in, uint8_t *out) {
	uint8_t s[16];
	unsigned int r, c, i;

	memcpy(s, in, 16);
	ref_add(s, w);
	for(r = 1; r < nr; r++) {
		uint8_t t;

		for(i = 0; i < 16; i++)
			s[i] = ref_sbox[s[i]];
		t = s[1]; s[1] = s[5]; s[5] = s[9]; s[9] = s[13]; s[13] = t;
		t = s[2]; s[2] = s[10]; s[10] = t; t = s[6]; s[6] = s[14]; s[14] = t;
		t = s[15]; s[15] = s[11]; s[11] = s[7]; s[7] = s[3]; s[3] = t;
		for(c = 0; c < 4; c++) {
			uint8_t *col = s + c * 4;
			uint8_t a0 = col[0], a1 = col[1], a2 = col[2], a3 = col[3];
			uint8_t mix = (uint8_t)(a0 ^ a1 ^ a2 ^ a3);

			col[0] ^= (uint8_t)(mix ^ ref_xtime((uint8_t)(a0 ^ a1)));
			col[1] ^= (uint8_t)(mix ^ ref_xtime((uint8_t)(a1 ^ a2)));
			col[2] ^= (uint8_t)(mix ^ ref_xtime((uint8_t)(a2 ^ a3)));
			col[3] ^= (uint8_t)(mix ^ ref_xtime((uint8_t)(a3 ^ a0)));
		}
		ref_add(s, w + 4u * r);
	}
	{
		uint8_t t;

		for(i = 0; i < 16; i++)
			s[i] = ref_sbox[s[i]];
		t = s[1]; s[1] = s[5]; s[5] = s[9]; s[9] = s[13]; s[13] = t;
		t = s[2]; s[2] = s[10]; s[10] = t; t = s[6]; s[6] = s[14]; s[14] = t;
		t = s[15]; s[15] = s[11]; s[11] = s[7]; s[7] = s[3]; s[3] = t;
	}
	ref_add(s, w + 4u * nr);
	memcpy(out, s, 16);
}

static void ref_dec(const uint32_t *w, unsigned int nr, const uint8_t *in, uint8_t *out) {
	uint8_t s[16];
	unsigned int r, c, i;

	memcpy(s, in, 16);
	ref_add(s, w + 4u * nr);
	for(r = nr - 1u; r >= 1u; r--) {
		uint8_t t;

		t = s[13]; s[13] = s[9]; s[9] = s[5]; s[5] = s[1]; s[1] = t;
		t = s[2]; s[2] = s[10]; s[10] = t; t = s[6]; s[6] = s[14]; s[14] = t;
		t = s[3]; s[3] = s[7]; s[7] = s[11]; s[11] = s[15]; s[15] = t;
		for(i = 0; i < 16; i++)
			s[i] = ref_inv[s[i]];
		ref_add(s, w + 4u * r);
		for(c = 0; c < 4; c++) {
			uint8_t *col = s + c * 4;
			uint8_t a0 = col[0], a1 = col[1], a2 = col[2], a3 = col[3];

			col[0] = (uint8_t)(ref_gmul(a0, 0x0e) ^ ref_gmul(a1, 0x0b) ^ ref_gmul(a2, 0x0d) ^ ref_gmul(a3, 0x09));
			col[1] = (uint8_t)(ref_gmul(a0, 0x09) ^ ref_gmul(a1, 0x0e) ^ ref_gmul(a2, 0x0b) ^ ref_gmul(a3, 0x0d));
			col[2] = (uint8_t)(ref_gmul(a0, 0x0d) ^ ref_gmul(a1, 0x09) ^ ref_gmul(a2, 0x0e) ^ ref_gmul(a3, 0x0b));
			col[3] = (uint8_t)(ref_gmul(a0, 0x0b) ^ ref_gmul(a1, 0x0d) ^ ref_gmul(a2, 0x09) ^ ref_gmul(a3, 0x0e));
		}
	}
	{
		uint8_t t;

		t = s[13]; s[13] = s[9]; s[9] = s[5]; s[5] = s[1]; s[1] = t;
		t = s[2]; s[2] = s[10]; s[10] = t; t = s[6]; s[6] = s[14]; s[14] = t;
		t = s[3]; s[3] = s[7]; s[7] = s[11]; s[11] = s[15]; s[15] = t;
	}
	for(i = 0; i < 16; i++)
		s[i] = ref_inv[s[i]];
	ref_add(s, w);
	memcpy(out, s, 16);
}

static uint32_t diff_state = 0x6D6F6E61u;

static uint32_t diff_rand(void) {
	uint32_t x = diff_state;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	diff_state = x;
	return(x);
}

static void diff_fill(uint8_t *p, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)diff_rand();
}

#define DIFF_N 100000u

static int diff_one(unsigned int keylen) {
	unsigned int n, nr;
	uint32_t w[60];
	uint8_t key[32], pt[16], ct[16], got[16], ref[16];
	mp_crypto_aes_t ctx;

	switch(keylen) {
	case 16: nr = 10; break;
	case 24: nr = 12; break;
	default: nr = 14; break;
	}
	for(n = 0; n < DIFF_N; n++) {
		diff_fill(key, keylen);
		diff_fill(pt, 16);
		diff_fill(ct, 16);
		ref_expand(w, key, keylen);
		if(mp_crypto_aes_init(&ctx, key, keylen) != TRUE)
			return(host_fail("aes diff init"));
		ref_enc(w, nr, pt, ref);
		if(mp_crypto_aes_update_block(&ctx, pt, 16, got) != 16 || memcmp(got, ref, 16) != 0) {
			fprintf(stderr, "aes diff enc %u at %u\n", keylen, n);
			return(1);
		}
		ref_dec(w, nr, ct, ref);
		if(mp_crypto_aes_update_block_inv(&ctx, ct, 16, got) != 16 || memcmp(got, ref, 16) != 0) {
			fprintf(stderr, "aes diff dec %u at %u\n", keylen, n);
			return(1);
		}
		mp_crypto_aes_free(&ctx);
	}
	return(0);
}

int main(void) {
	unsigned int i;
	uint8_t ct[16];
	uint8_t pt[16];
	uint8_t bad[16];
	mp_crypto_aes_t ctx;

	for(i = 0; i < AES_COUNT; i++) {
		unsigned int k = aes_vec[i].n[0];

		if(mp_crypto_aes_init(&ctx, aes_at(i, 0), k) != TRUE)
			return(host_fail("aes init"));
		if(mp_crypto_aes_update_block(&ctx, aes_at(i, 1), 16, ct) != 16 || !host_mem(ct, aes_at(i, 2), 16)) {
			fprintf(stderr, "aes %u\n", aes_vec[i].id);
			return(1);
		}
		if(mp_crypto_aes_update_block_inv(&ctx, ct, 16, pt) != 16 || !host_mem(pt, aes_at(i, 1), 16))
			return(host_fail("aes inv"));
		mp_crypto_aes_free(&ctx);
		host_valid_n++;
	}
	memset(bad, 1, sizeof(bad));
	if(mp_crypto_aes_init(&ctx, bad, 15) != FALSE || mp_crypto_aes_init(&ctx, bad, 33) != FALSE)
		return(host_fail("aes keylen"));
	host_invalid_n += 2;
	if(diff_one(16) || diff_one(24) || diff_one(32))
		return(1);
	host_valid_n += 3;
	printf("aes diff %u x 3 keys enc+dec ok\n", DIFF_N);
#ifdef MP_CRYPTO_SCA
	{
		uint8_t kept[16];

		memset(kept, 0x5a, sizeof(kept));
		test_mask_entropy_fail = 1;
		if(mp_crypto_aes_init(&ctx, aes_at(0, 0), 16) != FALSE)
			return(host_fail("aes entropy init"));
		test_mask_entropy_fail = 0;
		if(mp_crypto_aes_init(&ctx, aes_at(0, 0), 16) != TRUE)
			return(host_fail("aes entropy reinit"));
		test_mask_entropy_fail = 1;
		if(mp_crypto_aes_update_block(&ctx, aes_at(0, 1), 16, kept) != 0 || kept[0] != 0x5a)
			return(host_fail("aes entropy block"));
		if(mp_crypto_aes_update_block_inv(&ctx, aes_at(0, 2), 16, kept) != 0 || kept[0] != 0x5a)
			return(host_fail("aes entropy inv"));
		test_mask_entropy_fail = 0;
		mp_crypto_aes_free(&ctx);
	}
#endif
	memset(bad, 0x5a, sizeof(bad));
	if(mp_crypto_aes_init(&ctx, aes_at(0, 0), 16) != TRUE)
		return(host_fail("aes short init"));
	if(mp_crypto_aes_update_block(&ctx, aes_at(0, 1), 15, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("aes short"));
	if(mp_crypto_aes_update_block(&ctx, aes_at(0, 1), 0, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("aes empty"));
	if(mp_crypto_aes_update_block(&ctx, aes_at(0, 1), 17, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("aes long"));
	if(mp_crypto_aes_update_block_inv(&ctx, aes_at(0, 2), 8, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("aes short inv"));
	mp_crypto_aes_free(&ctx);
	host_invalid_n += 4;
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_aes_public_t pub;

		if(mp_crypto_aes_public_init(&pub, aes_at(0, 0), 16) != TRUE)
			return(host_fail("aes public short init"));
		if(mp_crypto_aes_public_update_block(&pub, aes_at(0, 1), 15, bad) != 0 || bad[0] != 0x5a)
			return(host_fail("aes public short"));
		mp_crypto_aes_public_free(&pub);
		host_invalid_n++;
	}
#endif
	host_report("aes");
	return(0);
}
