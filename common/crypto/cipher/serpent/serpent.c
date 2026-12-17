/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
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
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA       *
 *                                                                         *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#include <mp.h>

#ifdef SUPPORT_COMMON_CRYPTO_CIPHER_SERPENT

#include "serpent.h"
#include <crypto/ct.h>

/**
@defgroup mpCommonSerpent Serpent

@ingroup mpCommon

@brief Serpent block cipher (AES submission), one block at a time

128-bit block, 32 rounds, 33 subkeys of 128 bits. A key shorter than 256
bits is padded with a single 1 bit and then zeros. Round i uses S-box
i mod 8. The key schedule mixes with 0x9e3779b9 and rotates left by 11,
then applies S-box (3 - i) mod 8. The external byte order is the AES
submission order: byte 0 is the most significant byte of the 128-bit
integer. IP and FP are the submission transpose between that integer and
the bitslice columns, so the bytes match the submission KATs. The S-boxes
are AND/XOR/NOT circuits. Nothing branches on a key bit or a block bit.

@{
*/

#define _SERPENT_ROTL(x, n) (((x) << (n)) | ((x) >> (32u - (n))))
#define _SERPENT_ROTR(x, n) (((x) >> (n)) | ((x) << (32u - (n))))

/* out bit p comes from in bit (p mod 4) * 32 + (p / 4). */
static void _serpent_ip(uint32_t x[4]) {
	uint32_t y[4];
	unsigned int p;

	y[0] = y[1] = y[2] = y[3] = 0u;
	for(p = 0u; p < 128u; p++) {
		unsigned int src = ((p & 3u) << 5) + (p >> 2);
		uint32_t bit = (x[src >> 5] >> (src & 31u)) & 1u;

		y[p >> 5] |= mp_ct_mask(bit) & (1u << (p & 31u));
	}
	x[0] = y[0];
	x[1] = y[1];
	x[2] = y[2];
	x[3] = y[3];
	mp_crypto_wipe(y, sizeof(y));
}

/* Inverse of _serpent_ip. out bit p comes from in bit (p mod 32) * 4 + (p / 32). */
static void _serpent_fp(uint32_t x[4]) {
	uint32_t y[4];
	unsigned int p;

	y[0] = y[1] = y[2] = y[3] = 0u;
	for(p = 0u; p < 128u; p++) {
		unsigned int src = ((p & 31u) << 2) + (p >> 5);
		uint32_t bit = (x[src >> 5] >> (src & 31u)) & 1u;

		y[p >> 5] |= mp_ct_mask(bit) & (1u << (p & 31u));
	}
	x[0] = y[0];
	x[1] = y[1];
	x[2] = y[2];
	x[3] = y[3];
	mp_crypto_wipe(y, sizeof(y));
}

static void _serpent_lt(uint32_t x[4]) {
	uint32_t x0 = x[0], x1 = x[1], x2 = x[2], x3 = x[3];

	x0 = _SERPENT_ROTL(x0, 13);
	x2 = _SERPENT_ROTL(x2, 3);
	x1 ^= x0 ^ x2;
	x3 ^= x2 ^ (x0 << 3);
	x1 = _SERPENT_ROTL(x1, 1);
	x3 = _SERPENT_ROTL(x3, 7);
	x0 ^= x1 ^ x3;
	x2 ^= x3 ^ (x1 << 7);
	x0 = _SERPENT_ROTL(x0, 5);
	x2 = _SERPENT_ROTL(x2, 22);
	x[0] = x0;
	x[1] = x1;
	x[2] = x2;
	x[3] = x3;
}

static void _serpent_ilt(uint32_t x[4]) {
	uint32_t x0 = x[0], x1 = x[1], x2 = x[2], x3 = x[3];

	x2 = _SERPENT_ROTR(x2, 22);
	x0 = _SERPENT_ROTR(x0, 5);
	x2 ^= x3 ^ (x1 << 7);
	x0 ^= x1 ^ x3;
	x3 = _SERPENT_ROTR(x3, 7);
	x1 = _SERPENT_ROTR(x1, 1);
	x3 ^= x2 ^ (x0 << 3);
	x1 ^= x0 ^ x2;
	x2 = _SERPENT_ROTR(x2, 3);
	x0 = _SERPENT_ROTR(x0, 13);
	x[0] = x0;
	x[1] = x1;
	x[2] = x2;
	x[3] = x3;
}

/* Submission byte order: byte 0 is the most significant byte. */
static void _serpent_load(const uint8_t *in, uint32_t x[4]) {
	uint8_t raw[16];
	unsigned int i;

	for(i = 0u; i < 16u; i++)
		raw[i] = in[15u - i];
	for(i = 0u; i < 4u; i++)
		x[i] = mp_ct_load32(raw + (i << 2));
	mp_crypto_wipe(raw, sizeof(raw));
}

static void _serpent_store(uint8_t *out, const uint32_t x[4]) {
	uint8_t raw[16];
	unsigned int i;

	for(i = 0u; i < 4u; i++)
		mp_ct_store32(raw + (i << 2), x[i]);
	for(i = 0u; i < 16u; i++)
		out[i] = raw[15u - i];
	mp_crypto_wipe(raw, sizeof(raw));
}

#ifndef MP_CRYPTO_SCA
static void _serpent_xor_ip(uint32_t x[4], const uint32_t k[4]) {
	uint32_t t[4];
	unsigned int i;

	for(i = 0u; i < 4u; i++)
		t[i] = k[i];
	_serpent_ip(t);
	for(i = 0u; i < 4u; i++)
		x[i] ^= t[i];
	mp_crypto_wipe(t, sizeof(t));
}


static void _serpent_lt_hat(uint32_t x[4]) {
	_serpent_fp(x);
	_serpent_lt(x);
	_serpent_ip(x);
}

static void _serpent_ilt_hat(uint32_t x[4]) {
	_serpent_fp(x);
	_serpent_ilt(x);
	_serpent_ip(x);
}
#endif

#ifndef MP_CRYPTO_SCA
/* Algebraic normal form of the S-boxes. m[0] is the constant. */
static void _serpent_monomials(uint32_t m[16], uint32_t x0, uint32_t x1, uint32_t x2, uint32_t x3) {
	m[0] = ~0u;
	m[1] = x0;
	m[2] = x1;
	m[4] = x2;
	m[8] = x3;
	m[3] = m[1] & m[2];
	m[5] = m[1] & m[4];
	m[6] = m[2] & m[4];
	m[7] = m[1] & m[6];
	m[9] = m[1] & m[8];
	m[10] = m[2] & m[8];
	m[11] = m[1] & m[10];
	m[12] = m[4] & m[8];
	m[13] = m[1] & m[12];
	m[14] = m[2] & m[12];
	m[15] = m[1] & m[14];
}

static void _serpent_sbox_0(uint32_t x[4]) {
	uint32_t m[16], y0, y1, y2, y3;
	_serpent_monomials(m, x[0], x[1], x[2], x[3]);
	y0 = m[0] ^ m[1] ^ m[3] ^ m[4] ^ m[5] ^ m[6] ^ m[7] ^ m[8] ^ m[13] ^ m[14];
	y1 = m[0] ^ m[1] ^ m[5] ^ m[6] ^ m[7] ^ m[10] ^ m[13] ^ m[14];
	y2 = m[2] ^ m[3] ^ m[5] ^ m[7] ^ m[8] ^ m[10] ^ m[14];
	y3 = m[1] ^ m[2] ^ m[4] ^ m[8] ^ m[9];
	x[0] = y0;
	x[1] = y1;
	x[2] = y2;
	x[3] = y3;
	mp_crypto_wipe(m, sizeof(m));
}

static void _serpent_sbox_1(uint32_t x[4]) {
	uint32_t m[16], y0, y1, y2, y3;
	_serpent_monomials(m, x[0], x[1], x[2], x[3]);
	y0 = m[0] ^ m[1] ^ m[2] ^ m[6] ^ m[9] ^ m[12] ^ m[13] ^ m[14];
	y1 = m[0] ^ m[1] ^ m[3] ^ m[4] ^ m[5] ^ m[8] ^ m[10] ^ m[11] ^ m[13] ^ m[14];
	y2 = m[0] ^ m[2] ^ m[3] ^ m[4] ^ m[8];
	y3 = m[0] ^ m[2] ^ m[5] ^ m[8] ^ m[9] ^ m[11] ^ m[13] ^ m[14];
	x[0] = y0;
	x[1] = y1;
	x[2] = y2;
	x[3] = y3;
	mp_crypto_wipe(m, sizeof(m));
}

static void _serpent_sbox_2(uint32_t x[4]) {
	uint32_t m[16], y0, y1, y2, y3;
	_serpent_monomials(m, x[0], x[1], x[2], x[3]);
	y0 = m[2] ^ m[4] ^ m[5] ^ m[8];
	y1 = m[1] ^ m[2] ^ m[4] ^ m[6] ^ m[7] ^ m[9] ^ m[11] ^ m[12] ^ m[13];
	y2 = m[1] ^ m[2] ^ m[6] ^ m[8] ^ m[10] ^ m[11] ^ m[12] ^ m[13];
	y3 = m[0] ^ m[1] ^ m[2] ^ m[4] ^ m[7] ^ m[10];
	x[0] = y0;
	x[1] = y1;
	x[2] = y2;
	x[3] = y3;
	mp_crypto_wipe(m, sizeof(m));
}

static void _serpent_sbox_3(uint32_t x[4]) {
	uint32_t m[16], y0, y1, y2, y3;
	_serpent_monomials(m, x[0], x[1], x[2], x[3]);
	y0 = m[1] ^ m[2] ^ m[6] ^ m[8] ^ m[9] ^ m[12] ^ m[13] ^ m[14];
	y1 = m[1] ^ m[2] ^ m[5] ^ m[9] ^ m[11] ^ m[12] ^ m[13];
	y2 = m[1] ^ m[3] ^ m[4] ^ m[7] ^ m[8] ^ m[10] ^ m[11];
	y3 = m[1] ^ m[2] ^ m[3] ^ m[4] ^ m[5] ^ m[7] ^ m[8] ^ m[12] ^ m[13];
	x[0] = y0;
	x[1] = y1;
	x[2] = y2;
	x[3] = y3;
	mp_crypto_wipe(m, sizeof(m));
}

static void _serpent_sbox_4(uint32_t x[4]) {
	uint32_t m[16], y0, y1, y2, y3;
	_serpent_monomials(m, x[0], x[1], x[2], x[3]);
	y0 = m[0] ^ m[2] ^ m[3] ^ m[4] ^ m[8] ^ m[9] ^ m[10];
	y1 = m[1] ^ m[5] ^ m[6] ^ m[8] ^ m[10] ^ m[12] ^ m[13] ^ m[14];
	y2 = m[1] ^ m[3] ^ m[4] ^ m[6] ^ m[7] ^ m[10] ^ m[11] ^ m[12] ^ m[14];
	y3 = m[1] ^ m[2] ^ m[4] ^ m[6] ^ m[9] ^ m[10] ^ m[11];
	x[0] = y0;
	x[1] = y1;
	x[2] = y2;
	x[3] = y3;
	mp_crypto_wipe(m, sizeof(m));
}

static void _serpent_sbox_5(uint32_t x[4]) {
	uint32_t m[16], y0, y1, y2, y3;
	_serpent_monomials(m, x[0], x[1], x[2], x[3]);
	y0 = m[0] ^ m[2] ^ m[3] ^ m[4] ^ m[8] ^ m[9] ^ m[10];
	y1 = m[0] ^ m[1] ^ m[3] ^ m[4] ^ m[8] ^ m[10] ^ m[11] ^ m[12];
	y2 = m[0] ^ m[2] ^ m[5] ^ m[8] ^ m[11] ^ m[12] ^ m[13] ^ m[14];
	y3 = m[0] ^ m[1] ^ m[2] ^ m[4] ^ m[7] ^ m[8] ^ m[9] ^ m[13];
	x[0] = y0;
	x[1] = y1;
	x[2] = y2;
	x[3] = y3;
	mp_crypto_wipe(m, sizeof(m));
}

static void _serpent_sbox_6(uint32_t x[4]) {
	uint32_t m[16], y0, y1, y2, y3;
	_serpent_monomials(m, x[0], x[1], x[2], x[3]);
	y0 = m[0] ^ m[1] ^ m[2] ^ m[4] ^ m[5] ^ m[6] ^ m[7] ^ m[8] ^ m[11] ^ m[14];
	y1 = m[0] ^ m[2] ^ m[4] ^ m[9];
	y2 = m[0] ^ m[1] ^ m[3] ^ m[4] ^ m[6] ^ m[7] ^ m[10] ^ m[11] ^ m[12] ^ m[14];
	y3 = m[2] ^ m[3] ^ m[4] ^ m[5] ^ m[7] ^ m[8] ^ m[12] ^ m[14];
	x[0] = y0;
	x[1] = y1;
	x[2] = y2;
	x[3] = y3;
	mp_crypto_wipe(m, sizeof(m));
}

static void _serpent_sbox_7(uint32_t x[4]) {
	uint32_t m[16], y0, y1, y2, y3;
	_serpent_monomials(m, x[0], x[1], x[2], x[3]);
	y0 = m[0] ^ m[3] ^ m[4] ^ m[9] ^ m[10] ^ m[12] ^ m[13] ^ m[14];
	y1 = m[2] ^ m[3] ^ m[4] ^ m[5] ^ m[6] ^ m[8] ^ m[9] ^ m[11] ^ m[13];
	y2 = m[1] ^ m[2] ^ m[4] ^ m[7] ^ m[8] ^ m[9] ^ m[10] ^ m[11] ^ m[14];
	y3 = m[1] ^ m[2] ^ m[4] ^ m[5] ^ m[7] ^ m[9];
	x[0] = y0;
	x[1] = y1;
	x[2] = y2;
	x[3] = y3;
	mp_crypto_wipe(m, sizeof(m));
}

static void _serpent_sbox(uint32_t x[4], unsigned int which) {
	switch(which & 7u) {
	case 0: _serpent_sbox_0(x); break;
	case 1: _serpent_sbox_1(x); break;
	case 2: _serpent_sbox_2(x); break;
	case 3: _serpent_sbox_3(x); break;
	case 4: _serpent_sbox_4(x); break;
	case 5: _serpent_sbox_5(x); break;
	case 6: _serpent_sbox_6(x); break;
	case 7: _serpent_sbox_7(x); break;
	}
}

static void _serpent_isbox_0(uint32_t x[4]) {
	uint32_t m[16], y0, y1, y2, y3;
	_serpent_monomials(m, x[0], x[1], x[2], x[3]);
	y0 = m[0] ^ m[3] ^ m[4] ^ m[6] ^ m[9] ^ m[10] ^ m[11] ^ m[12] ^ m[13] ^ m[14];
	y1 = m[1] ^ m[2] ^ m[4] ^ m[5] ^ m[10] ^ m[13] ^ m[14];
	y2 = m[0] ^ m[1] ^ m[2] ^ m[3] ^ m[4] ^ m[8];
	y3 = m[0] ^ m[1] ^ m[6] ^ m[8] ^ m[11] ^ m[12] ^ m[13] ^ m[14];
	x[0] = y0;
	x[1] = y1;
	x[2] = y2;
	x[3] = y3;
	mp_crypto_wipe(m, sizeof(m));
}

static void _serpent_isbox_1(uint32_t x[4]) {
	uint32_t m[16], y0, y1, y2, y3;
	_serpent_monomials(m, x[0], x[1], x[2], x[3]);
	y0 = m[0] ^ m[1] ^ m[2] ^ m[3] ^ m[7] ^ m[10] ^ m[13] ^ m[14];
	y1 = m[2] ^ m[4] ^ m[7] ^ m[8] ^ m[9] ^ m[10] ^ m[13] ^ m[14];
	y2 = m[0] ^ m[1] ^ m[2] ^ m[5] ^ m[6] ^ m[7] ^ m[8] ^ m[13];
	y3 = m[1] ^ m[4] ^ m[8] ^ m[10];
	x[0] = y0;
	x[1] = y1;
	x[2] = y2;
	x[3] = y3;
	mp_crypto_wipe(m, sizeof(m));
}

static void _serpent_isbox_2(uint32_t x[4]) {
	uint32_t m[16], y0, y1, y2, y3;
	_serpent_monomials(m, x[0], x[1], x[2], x[3]);
	y0 = m[1] ^ m[2] ^ m[4] ^ m[6] ^ m[10];
	y1 = m[2] ^ m[3] ^ m[4] ^ m[9] ^ m[11] ^ m[12] ^ m[13];
	y2 = m[0] ^ m[1] ^ m[3] ^ m[4] ^ m[8] ^ m[9] ^ m[10] ^ m[11] ^ m[13];
	y3 = m[0] ^ m[3] ^ m[6] ^ m[7] ^ m[8] ^ m[13];
	x[0] = y0;
	x[1] = y1;
	x[2] = y2;
	x[3] = y3;
	mp_crypto_wipe(m, sizeof(m));
}

static void _serpent_isbox_3(uint32_t x[4]) {
	uint32_t m[16], y0, y1, y2, y3;
	_serpent_monomials(m, x[0], x[1], x[2], x[3]);
	y0 = m[1] ^ m[4] ^ m[6] ^ m[8] ^ m[9] ^ m[10] ^ m[14];
	y1 = m[2] ^ m[4] ^ m[6] ^ m[7] ^ m[8] ^ m[9] ^ m[13] ^ m[14];
	y2 = m[3] ^ m[5] ^ m[6] ^ m[9] ^ m[10] ^ m[11] ^ m[12] ^ m[13];
	y3 = m[1] ^ m[2] ^ m[4] ^ m[5] ^ m[7] ^ m[9] ^ m[11] ^ m[12];
	x[0] = y0;
	x[1] = y1;
	x[2] = y2;
	x[3] = y3;
	mp_crypto_wipe(m, sizeof(m));
}

static void _serpent_isbox_4(uint32_t x[4]) {
	uint32_t m[16], y0, y1, y2, y3;
	_serpent_monomials(m, x[0], x[1], x[2], x[3]);
	y0 = m[0] ^ m[1] ^ m[2] ^ m[4] ^ m[8] ^ m[9] ^ m[11] ^ m[12] ^ m[13];
	y1 = m[3] ^ m[4] ^ m[5] ^ m[8] ^ m[9] ^ m[13];
	y2 = m[0] ^ m[1] ^ m[2] ^ m[3] ^ m[4] ^ m[5] ^ m[7] ^ m[8] ^ m[10] ^ m[11];
	y3 = m[2] ^ m[3] ^ m[4] ^ m[9] ^ m[11] ^ m[12];
	x[0] = y0;
	x[1] = y1;
	x[2] = y2;
	x[3] = y3;
	mp_crypto_wipe(m, sizeof(m));
}

static void _serpent_isbox_5(uint32_t x[4]) {
	uint32_t m[16], y0, y1, y2, y3;
	_serpent_monomials(m, x[0], x[1], x[2], x[3]);
	y0 = m[1] ^ m[6] ^ m[8] ^ m[11];
	y1 = m[1] ^ m[2] ^ m[5] ^ m[6] ^ m[7] ^ m[8] ^ m[9] ^ m[11];
	y2 = m[1] ^ m[3] ^ m[4] ^ m[10] ^ m[11] ^ m[13];
	y3 = m[0] ^ m[2] ^ m[3] ^ m[4] ^ m[7] ^ m[9];
	x[0] = y0;
	x[1] = y1;
	x[2] = y2;
	x[3] = y3;
	mp_crypto_wipe(m, sizeof(m));
}

static void _serpent_isbox_6(uint32_t x[4]) {
	uint32_t m[16], y0, y1, y2, y3;
	_serpent_monomials(m, x[0], x[1], x[2], x[3]);
	y0 = m[0] ^ m[1] ^ m[3] ^ m[5] ^ m[6] ^ m[7] ^ m[8] ^ m[11] ^ m[14];
	y1 = m[0] ^ m[2] ^ m[4] ^ m[5] ^ m[8];
	y2 = m[0] ^ m[1] ^ m[2] ^ m[6] ^ m[10] ^ m[11] ^ m[12] ^ m[14];
	y3 = m[0] ^ m[2] ^ m[3] ^ m[4] ^ m[6] ^ m[7] ^ m[8] ^ m[9] ^ m[11] ^ m[12] ^ m[14];
	x[0] = y0;
	x[1] = y1;
	x[2] = y2;
	x[3] = y3;
	mp_crypto_wipe(m, sizeof(m));
}

static void _serpent_isbox_7(uint32_t x[4]) {
	uint32_t m[16], y0, y1, y2, y3;
	_serpent_monomials(m, x[0], x[1], x[2], x[3]);
	y0 = m[0] ^ m[1] ^ m[2] ^ m[6] ^ m[10] ^ m[11] ^ m[12] ^ m[14];
	y1 = m[0] ^ m[1] ^ m[4] ^ m[6] ^ m[8] ^ m[9] ^ m[10] ^ m[13] ^ m[14];
	y2 = m[2] ^ m[5] ^ m[8] ^ m[11] ^ m[12] ^ m[13];
	y3 = m[3] ^ m[4] ^ m[7] ^ m[9] ^ m[10] ^ m[11];
	x[0] = y0;
	x[1] = y1;
	x[2] = y2;
	x[3] = y3;
	mp_crypto_wipe(m, sizeof(m));
}

static void _serpent_isbox(uint32_t x[4], unsigned int which) {
	switch(which & 7u) {
	case 0: _serpent_isbox_0(x); break;
	case 1: _serpent_isbox_1(x); break;
	case 2: _serpent_isbox_2(x); break;
	case 3: _serpent_isbox_3(x); break;
	case 4: _serpent_isbox_4(x); break;
	case 5: _serpent_isbox_5(x); break;
	case 6: _serpent_isbox_6(x); break;
	case 7: _serpent_isbox_7(x); break;
	}
}


static void _serpent_sbox_hat(uint32_t x[4], unsigned int which) {
	_serpent_fp(x);
	_serpent_sbox(x, which);
	_serpent_ip(x);
}

static void _serpent_isbox_hat(uint32_t x[4], unsigned int which) {
	_serpent_fp(x);
	_serpent_isbox(x, which);
	_serpent_ip(x);
}

static void _serpent_expand(uint32_t ks[MP_CRYPTO_SERPENT_KEYS][4], const uint8_t *key, unsigned int keylen) {
	uint8_t raw[32];
	uint32_t w[8], p[4];
	unsigned int i, round, j;

	for(i = 0u; i < 32u; i++)
		raw[i] = 0u;
	for(i = 0u; i < keylen; i++)
		raw[i] = key[keylen - 1u - i];
	if(keylen < 32u)
		raw[keylen] = 1u;
	for(i = 0u; i < 8u; i++)
		w[i] = mp_ct_load32(raw + (i << 2));
	mp_crypto_wipe(raw, sizeof(raw));
	for(round = 0u; round < MP_CRYPTO_SERPENT_KEYS; round++) {
		for(j = 0u; j < 4u; j++) {
			unsigned int n = (round << 2) + j;
			uint32_t t = w[0] ^ w[3] ^ w[5] ^ w[7] ^ 0x9e3779b9u ^ (uint32_t)n;

			t = _SERPENT_ROTL(t, 11);
			w[0] = w[1];
			w[1] = w[2];
			w[2] = w[3];
			w[3] = w[4];
			w[4] = w[5];
			w[5] = w[6];
			w[6] = w[7];
			w[7] = t;
			p[j] = t;
		}
		/* S-box index (3 - round) mod 8. The subtraction wraps; 2^32 is divisible by 8. */
		_serpent_sbox(p, (3u - round) & 7u);
		for(j = 0u; j < 4u; j++)
			ks[round][j] = p[j];
	}
	mp_crypto_wipe(w, sizeof(w));
	mp_crypto_wipe(p, sizeof(p));
}

static void _serpent_encrypt(const uint32_t ks[MP_CRYPTO_SERPENT_KEYS][4], const uint8_t *in, uint8_t *out) {
	uint32_t x[4];
	unsigned int r;

	_serpent_load(in, x);
	_serpent_ip(x);
	for(r = 0u; r < 31u; r++) {
		_serpent_xor_ip(x, ks[r]);
		_serpent_sbox_hat(x, r & 7u);
		_serpent_lt_hat(x);
	}
	_serpent_xor_ip(x, ks[31]);
	_serpent_sbox_hat(x, 7u);
	_serpent_xor_ip(x, ks[32]);
	_serpent_fp(x);
	_serpent_store(out, x);
	mp_crypto_wipe(x, sizeof(x));
}

static void _serpent_decrypt(const uint32_t ks[MP_CRYPTO_SERPENT_KEYS][4], const uint8_t *in, uint8_t *out) {
	uint32_t x[4];
	unsigned int r;

	_serpent_load(in, x);
	_serpent_ip(x);
	_serpent_xor_ip(x, ks[32]);
	_serpent_isbox_hat(x, 7u);
	_serpent_xor_ip(x, ks[31]);
	r = 31u;
	while(r-- != 0u) {
		_serpent_ilt_hat(x);
		_serpent_isbox_hat(x, r & 7u);
		_serpent_xor_ip(x, ks[r]);
	}
	_serpent_fp(x);
	_serpent_store(out, x);
	mp_crypto_wipe(x, sizeof(x));
}

#endif

#ifdef MP_CRYPTO_SCA
#include "serpent_sca.c"
#endif

/**
 * @brief Start a Serpent context
 *
 * @param[in] ctx Uninitialised context, or one already started
 * @param[in] key 16, 24 or 32 key bytes, submission byte order
 * @param[in] keylen Length of key
 * @return TRUE when the key is accepted
 */
mp_ret_t mp_crypto_serpent_init(mp_crypto_serpent_t *ctx, const void *key, unsigned int keylen) {
	if(!ctx || !key || (keylen != 16u && keylen != 24u && keylen != 32u))
		return(FALSE);
	mp_crypto_wipe(ctx, sizeof(*ctx));
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_mask_rng_t rng;

		if(mp_crypto_mask_start(&rng) != TRUE) {
			mp_crypto_wipe(ctx, sizeof(*ctx));
			return(FALSE);
		}
		_serpent_expand_sca(ctx, (const uint8_t *)key, keylen, &rng);
		mp_crypto_mask_stop(&rng);
	}
#else
	_serpent_expand(ctx->k, (const uint8_t *)key, keylen);
#endif
	ctx->rounds = 32u;
	return(TRUE);
}

/**
 * @brief Encrypt one block
 *
 * @param[in] ctx Started context
 * @param[in] in 16 bytes
 * @param[in] inlen Must be 16
 * @param[out] out 16 bytes, written only on success. May alias in.
 * @return 16, or 0 and out unchanged
 */
unsigned int mp_crypto_serpent_update_block(mp_crypto_serpent_t *ctx, const void *in, unsigned int inlen, uint8_t *out) {
	if(!ctx || !ctx->rounds || !in || !out || inlen != MP_CRYPTO_SERPENT_BLOCK)
		return(0);
#ifdef MP_CRYPTO_SCA
	return(_serpent_pub(ctx, (const uint8_t *)in, out, 0));
#else
	_serpent_encrypt(ctx->k, (const uint8_t *)in, out);
	return(MP_CRYPTO_SERPENT_BLOCK);
#endif
}

/**
 * @brief Decrypt one block
 *
 * @param[in] ctx Started context
 * @param[in] in 16 bytes
 * @param[in] inlen Must be 16
 * @param[out] out 16 bytes, written only on success. May alias in.
 * @return 16, or 0 and out unchanged
 */
unsigned int mp_crypto_serpent_update_block_inv(mp_crypto_serpent_t *ctx, const void *in, unsigned int inlen, uint8_t *out) {
	if(!ctx || !ctx->rounds || !in || !out || inlen != MP_CRYPTO_SERPENT_BLOCK)
		return(0);
#ifdef MP_CRYPTO_SCA
	return(_serpent_pub(ctx, (const uint8_t *)in, out, 1));
#else
	_serpent_decrypt(ctx->k, (const uint8_t *)in, out);
	return(MP_CRYPTO_SERPENT_BLOCK);
#endif
}

/**
 * @brief Drop a Serpent context
 *
 * @param[in] ctx Started context, or NULL
 */
void mp_crypto_serpent_free(mp_crypto_serpent_t *ctx) {
	if(!ctx)
		return;
	mp_crypto_wipe(ctx, sizeof(*ctx));
}

/**@}*/

#endif
