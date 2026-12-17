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

#ifdef SUPPORT_COMMON_CRYPTO_CIPHER_ARIA

#include "aria.h"
#include <crypto/ct.h>
#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonAria ARIA

@ingroup mpCommon

@brief ARIA block cipher (RFC 5794), one block at a time

128-bit block. A 128-bit key is 12 rounds, 192 is 14, 256 is 16, and
each length adds one more round key. The caller owns the context.
Decryption is the encryption network on the decryption round keys of
RFC 5794 section 2.2. The round index and the key length are public.
Nothing branches on a key byte.

S1 is the AES S-box. The nonlinear core is the Boyar-Peralta circuit
already used for AES and SM4 (x^254 in GF(2^8)/(x^8+x^4+x^3+x+1),
0 stays 0, 32 ANDs), including the AES affine. S2 is one more fixed
affine of that output. S1^{-1} is the AES inverse affine, that
circuit, and the inverse affine again. S2^{-1} is its own input
affine, the circuit, and the AES inverse affine. There is no 256-byte
table. Four bytes that share a box occupy four lanes of one circuit,
so a substitution layer is four circuits.

RFC 5794 odd rounds (the first, third, and so on) use type 1:
S1, S2, S1^{-1}, S2^{-1} across the 16 bytes. Even rounds, including
the final substitution, use type 2: S1^{-1}, S2^{-1}, S1, S2. The
final round has no diffusion. Diffusion is the RFC 5794 involution,
XOR only.

The key schedule builds W0..W3 with FO, FE and the public constants
C1, C2, C3, then the round keys by the RFC rotations.

With MP_CRYPTO_SCA the schedule and both directions stay in Boolean
shares. Linear steps run share by share, the affine constant hits
share 0, and each AND is mp_crypto_mask_and. The public block is
opened only at the end of mp_crypto_aria_update_block() / _inv().
Init and each block fail closed when mask entropy is missing; they
do not run the plain cipher. Rounds depend on each other, so they
are not shuffled.

@{
*/

#define _ARIA_LANES 0xFu
#define _ARIA_BOX_S1 0u
#define _ARIA_BOX_S2 1u
#define _ARIA_BOX_S1I 2u
#define _ARIA_BOX_S2I 3u

/* S2(x) = this affine of S1(x). Bit i of a row selects input bit i. */
#define _ARIA_S2_C 0x88u
static const uint8_t _aria_s2_rows[8] = {
	0x83, 0x12, 0xf3, 0x96, 0x32, 0x1a, 0xa0, 0xe7
};

/* FIPS 197 inverse affine. S1^{-1} wraps the AES S-box with this map. */
#define _ARIA_INV_C 0x05u
static const uint8_t _aria_inv_rows[8] = {
	0xa4, 0x49, 0x92, 0x25, 0x4a, 0x94, 0x29, 0x52
};

/* Input affine of S2^{-1}, before the AES S-box. The output map is _aria_inv. */
#define _ARIA_S2I_C 0x2cu
static const uint8_t _aria_s2i_rows[8] = {
	0x18, 0x64, 0x50, 0xc7, 0x37, 0xd6, 0xbd, 0xc9
};

static const uint8_t _aria_c1[16] = {
	0x51, 0x7c, 0xc1, 0xb7, 0x27, 0x22, 0x0a, 0x94, 0xfe, 0x13, 0xab, 0xe8, 0xfa, 0x9a, 0x6e, 0xe0
};
static const uint8_t _aria_c2[16] = {
	0x6d, 0xb1, 0x4a, 0xcc, 0x9e, 0x21, 0xc8, 0x20, 0xff, 0x28, 0xb1, 0xd5, 0xef, 0x5d, 0xe2, 0xb0
};
static const uint8_t _aria_c3[16] = {
	0xdb, 0x92, 0x37, 0x1d, 0x21, 0x26, 0xe9, 0x70, 0x03, 0x24, 0x97, 0x75, 0x04, 0xe8, 0xc9, 0x0e
};

/* Public key length. 128 uses C1,C2,C3; 192 uses C2,C3,C1; 256 uses C3,C1,C2. */
static const uint8_t *_aria_ck(unsigned int keylen, unsigned int which) {
	if(keylen == 24u) {
		if(which == 0u)
			return(_aria_c2);
		if(which == 1u)
			return(_aria_c3);
		return(_aria_c1);
	}
	if(keylen == 32u) {
		if(which == 0u)
			return(_aria_c3);
		if(which == 1u)
			return(_aria_c1);
		return(_aria_c2);
	}
	if(which == 0u)
		return(_aria_c1);
	if(which == 1u)
		return(_aria_c2);
	return(_aria_c3);
}

static unsigned int _aria_rounds_of(unsigned int keylen) {
	if(keylen == 16u)
		return(12u);
	if(keylen == 24u)
		return(14u);
	if(keylen == 32u)
		return(16u);
	return(0u);
}

/* Output bit i is the parity of input bits selected by row i, then XOR c.
 * q[0] is the low bit of each lane. lanes is 0xF for the four bytes.
 */
static void _aria_affine(uint32_t q[8], const uint8_t rows[8], uint8_t c, uint32_t lanes) {
	uint32_t in[8];
	unsigned int i, j;

	for(i = 0; i < 8u; i++)
		in[i] = q[i];
	for(i = 0; i < 8u; i++) {
		uint32_t y = 0;

		if((c >> i) & 1u)
			y = lanes;
		for(j = 0; j < 8u; j++) {
			if((rows[i] >> j) & 1u)
				y ^= in[j];
		}
		q[i] = y;
	}
	mp_crypto_wipe(in, sizeof(in));
}

/* Lane 0 is the least significant byte. Bits of one lane never mix. */
static void _aria_split(uint32_t q[8], uint32_t w) {
	unsigned int k;

	for(k = 0; k < 8u; k++) {
		uint32_t s = w >> k;

		q[k] = (s & 1u)
			| ((s & 0x100u) >> 7)
			| ((s & 0x10000u) >> 14)
			| ((s & 0x1000000u) >> 21);
	}
}

static uint32_t _aria_join(const uint32_t q[8]) {
	uint32_t w = 0;
	unsigned int k, lane;

	for(k = 0; k < 8u; k++) {
		uint32_t p = q[k] & _ARIA_LANES;

		for(lane = 0; lane < 4u; lane++)
			w |= ((p >> lane) & 1u) << (8u * lane + k);
	}
	return(w);
}

static void _aria_diffuse(uint8_t x[16]) {
	uint8_t y[16];
	unsigned int i;

	y[0] = (uint8_t)(x[3] ^ x[4] ^ x[6] ^ x[8] ^ x[9] ^ x[13] ^ x[14]);
	y[1] = (uint8_t)(x[2] ^ x[5] ^ x[7] ^ x[8] ^ x[9] ^ x[12] ^ x[15]);
	y[2] = (uint8_t)(x[1] ^ x[4] ^ x[6] ^ x[10] ^ x[11] ^ x[12] ^ x[15]);
	y[3] = (uint8_t)(x[0] ^ x[5] ^ x[7] ^ x[10] ^ x[11] ^ x[13] ^ x[14]);
	y[4] = (uint8_t)(x[0] ^ x[2] ^ x[5] ^ x[8] ^ x[11] ^ x[14] ^ x[15]);
	y[5] = (uint8_t)(x[1] ^ x[3] ^ x[4] ^ x[9] ^ x[10] ^ x[14] ^ x[15]);
	y[6] = (uint8_t)(x[0] ^ x[2] ^ x[7] ^ x[9] ^ x[10] ^ x[12] ^ x[13]);
	y[7] = (uint8_t)(x[1] ^ x[3] ^ x[6] ^ x[8] ^ x[11] ^ x[12] ^ x[13]);
	y[8] = (uint8_t)(x[0] ^ x[1] ^ x[4] ^ x[7] ^ x[10] ^ x[13] ^ x[15]);
	y[9] = (uint8_t)(x[0] ^ x[1] ^ x[5] ^ x[6] ^ x[11] ^ x[12] ^ x[14]);
	y[10] = (uint8_t)(x[2] ^ x[3] ^ x[5] ^ x[6] ^ x[8] ^ x[13] ^ x[15]);
	y[11] = (uint8_t)(x[2] ^ x[3] ^ x[4] ^ x[7] ^ x[9] ^ x[12] ^ x[14]);
	y[12] = (uint8_t)(x[1] ^ x[2] ^ x[6] ^ x[7] ^ x[9] ^ x[11] ^ x[12]);
	y[13] = (uint8_t)(x[0] ^ x[3] ^ x[6] ^ x[7] ^ x[8] ^ x[10] ^ x[13]);
	y[14] = (uint8_t)(x[0] ^ x[3] ^ x[4] ^ x[5] ^ x[9] ^ x[11] ^ x[14]);
	y[15] = (uint8_t)(x[1] ^ x[2] ^ x[4] ^ x[5] ^ x[8] ^ x[10] ^ x[15]);
	for(i = 0; i < 16u; i++)
		x[i] = y[i];
	mp_crypto_wipe(y, sizeof(y));
}

/* idx and mix are the public round number and direction, not key material. */
static unsigned int _aria_idx(unsigned int rounds, unsigned int r, int inv, int final) {
	if(!inv)
		return(final ? rounds : r);
	if(final)
		return(0u);
	if(r == 0u)
		return(rounds);
	return(rounds - r);
}

static int _aria_mix(unsigned int r, int inv, int final) {
	return(inv && !final && r != 0u);
}

static void _aria_select(uint8_t dst[16], const uint8_t src[16], int mix) {
	unsigned int i;

	for(i = 0; i < 16u; i++)
		dst[i] = src[i];
	if(mix)
		_aria_diffuse(dst);
}

typedef struct _aria_w_s {
	uint64_t hi;
	uint64_t lo;
} _aria_w;

static _aria_w _aria_load(const uint8_t p[16]) {
	_aria_w w;
	unsigned int i;

	w.hi = 0;
	w.lo = 0;
	for(i = 0; i < 8u; i++) {
		w.hi = (w.hi << 8) | p[i];
		w.lo = (w.lo << 8) | p[8u + i];
	}
	return(w);
}

static void _aria_store(uint8_t p[16], _aria_w w) {
	int i;

	for(i = 7; i >= 0; i--) {
		p[i] = (uint8_t)w.hi;
		p[i + 8] = (uint8_t)w.lo;
		w.hi >>= 8;
		w.lo >>= 8;
	}
}

static _aria_w _aria_xorw(_aria_w a, _aria_w b) {
	_aria_w r;

	r.hi = a.hi ^ b.hi;
	r.lo = a.lo ^ b.lo;
	return(r);
}

static _aria_w _aria_rotr19(_aria_w a) {
	_aria_w r;

	r.hi = (a.hi >> 19) | (a.lo << 45);
	r.lo = (a.lo >> 19) | (a.hi << 45);
	return(r);
}

static _aria_w _aria_rotr31(_aria_w a) {
	_aria_w r;

	r.hi = (a.hi >> 31) | (a.lo << 33);
	r.lo = (a.lo >> 31) | (a.hi << 33);
	return(r);
}

/* Left 19 is right 109: swap the halves, then right 45. */
static _aria_w _aria_rotl19(_aria_w a) {
	_aria_w r;

	r.hi = (a.lo >> 45) | (a.hi << 19);
	r.lo = (a.hi >> 45) | (a.lo << 19);
	return(r);
}

/* Left 61 is right 67: swap the halves, then right 3. */
static _aria_w _aria_rotl61(_aria_w a) {
	_aria_w r;

	r.hi = (a.lo >> 3) | (a.hi << 61);
	r.lo = (a.hi >> 3) | (a.lo << 61);
	return(r);
}

/* Left 31 is right 97: swap the halves, then right 33. */
static _aria_w _aria_rotl31(_aria_w a) {
	_aria_w r;

	r.hi = (a.lo >> 33) | (a.hi << 31);
	r.lo = (a.hi >> 33) | (a.lo << 31);
	return(r);
}

static void _aria_ek_quad(uint8_t ek[][16], unsigned int base, const uint8_t w0[16], const uint8_t w1[16], const uint8_t w2[16], const uint8_t w3[16], unsigned int which) {
	_aria_w a0 = _aria_load(w0);
	_aria_w a1 = _aria_load(w1);
	_aria_w a2 = _aria_load(w2);
	_aria_w a3 = _aria_load(w3);
	_aria_w r0, r1, r2, r3;

	if(which == 0u) {
		r0 = _aria_rotr19(a1);
		r1 = _aria_rotr19(a2);
		r2 = _aria_rotr19(a3);
		r3 = _aria_rotr19(a0);
	}
	else if(which == 1u) {
		r0 = _aria_rotr31(a1);
		r1 = _aria_rotr31(a2);
		r2 = _aria_rotr31(a3);
		r3 = _aria_rotr31(a0);
	}
	else if(which == 2u) {
		r0 = _aria_rotl61(a1);
		r1 = _aria_rotl61(a2);
		r2 = _aria_rotl61(a3);
		r3 = _aria_rotl61(a0);
	}
	else {
		r0 = _aria_rotl31(a1);
		r1 = _aria_rotl31(a2);
		r2 = _aria_rotl31(a3);
		r3 = _aria_rotl31(a0);
	}
	_aria_store(ek[base], _aria_xorw(a0, r0));
	_aria_store(ek[base + 1u], _aria_xorw(a1, r1));
	_aria_store(ek[base + 2u], _aria_xorw(a2, r2));
	_aria_store(ek[base + 3u], _aria_xorw(r3, a3));
	mp_crypto_wipe(&a0, sizeof(a0));
	mp_crypto_wipe(&a1, sizeof(a1));
	mp_crypto_wipe(&a2, sizeof(a2));
	mp_crypto_wipe(&a3, sizeof(a3));
	mp_crypto_wipe(&r0, sizeof(r0));
	mp_crypto_wipe(&r1, sizeof(r1));
	mp_crypto_wipe(&r2, sizeof(r2));
	mp_crypto_wipe(&r3, sizeof(r3));
}

static void _aria_ek_all(uint8_t ek[][16], const uint8_t w0[16], const uint8_t w1[16], const uint8_t w2[16], const uint8_t w3[16]) {
	_aria_w a, b, t;

	_aria_ek_quad(ek, 0, w0, w1, w2, w3, 0);
	_aria_ek_quad(ek, 4, w0, w1, w2, w3, 1);
	_aria_ek_quad(ek, 8, w0, w1, w2, w3, 2);
	_aria_ek_quad(ek, 12, w0, w1, w2, w3, 3);
	a = _aria_load(w0);
	b = _aria_load(w1);
	b = _aria_rotl19(b);
	t = _aria_xorw(a, b);
	_aria_store(ek[16], t);
	mp_crypto_wipe(&a, sizeof(a));
	mp_crypto_wipe(&b, sizeof(b));
	mp_crypto_wipe(&t, sizeof(t));
}

#ifndef MP_CRYPTO_SCA
__attribute__((noinline))
static void _aria_sbox(uint32_t *q) {
	uint32_t v[30];
	v[0] = q[7];
	v[1] = q[6];
	v[2] = q[5];
	v[3] = q[4];
	v[4] = q[3];
	v[5] = q[2];
	v[6] = q[1];
	v[7] = q[0];
	v[8] = v[3] ^ v[5];
	v[9] = v[0] ^ v[6];
	v[10] = v[0] ^ v[3];
	v[11] = v[0] ^ v[5];
	v[12] = v[1] ^ v[2];
	v[2] = v[12] ^ v[7];
	v[13] = v[2] ^ v[3];
	v[3] = v[9] ^ v[8];
	v[14] = v[2] ^ v[0];
	v[15] = v[2] ^ v[6];
	v[6] = v[15] ^ v[11];
	v[16] = v[4] ^ v[3];
	v[4] = v[16] ^ v[5];
	v[5] = v[16] ^ v[1];
	v[1] = v[4] ^ v[7];
	v[16] = v[4] ^ v[12];
	v[17] = v[5] ^ v[10];
	v[18] = v[7] ^ v[17];
	v[19] = v[16] ^ v[17];
	v[20] = v[16] ^ v[11];
	v[21] = v[12] ^ v[17];
	v[12] = v[9] ^ v[21];
	v[22] = v[0] ^ v[21];
	v[0] = v[3] & v[4];
	v[23] = v[6] & v[1];
	v[24] = v[23] ^ v[0];
	v[23] = v[13] & v[7];
	v[25] = v[23] ^ v[0];
	v[0] = v[9] & v[21];
	v[23] = v[15] & v[2];
	v[26] = v[23] ^ v[0];
	v[23] = v[14] & v[18];
	v[27] = v[23] ^ v[0];
	v[0] = v[10] & v[17];
	v[23] = v[8] & v[19];
	v[28] = v[23] ^ v[0];
	v[23] = v[11] & v[16];
	v[29] = v[23] ^ v[0];
	v[0] = v[24] ^ v[5];
	v[5] = v[25] ^ v[20];
	v[20] = v[26] ^ v[12];
	v[12] = v[27] ^ v[22];
	v[22] = v[0] ^ v[28];
	v[0] = v[5] ^ v[29];
	v[5] = v[20] ^ v[28];
	v[20] = v[12] ^ v[29];
	v[12] = v[22] ^ v[0];
	v[23] = v[22] & v[5];
	v[22] = v[20] ^ v[23];
	v[24] = v[12] & v[22];
	v[25] = v[24] ^ v[0];
	v[24] = v[5] ^ v[20];
	v[26] = v[0] ^ v[23];
	v[0] = v[26] & v[24];
	v[23] = v[0] ^ v[20];
	v[0] = v[5] ^ v[23];
	v[5] = v[22] ^ v[23];
	v[24] = v[20] & v[5];
	v[5] = v[24] ^ v[0];
	v[0] = v[22] ^ v[24];
	v[20] = v[25] & v[0];
	v[0] = v[12] ^ v[20];
	v[12] = v[0] ^ v[5];
	v[20] = v[25] ^ v[23];
	v[22] = v[25] ^ v[0];
	v[24] = v[23] ^ v[5];
	v[26] = v[20] ^ v[12];
	v[27] = v[24] & v[4];
	v[4] = v[5] & v[1];
	v[1] = v[23] & v[7];
	v[7] = v[22] & v[21];
	v[21] = v[0] & v[2];
	v[2] = v[25] & v[18];
	v[18] = v[20] & v[17];
	v[17] = v[26] & v[19];
	v[19] = v[12] & v[16];
	v[16] = v[24] & v[3];
	v[3] = v[5] & v[6];
	v[5] = v[23] & v[13];
	v[6] = v[22] & v[9];
	v[9] = v[0] & v[15];
	v[0] = v[25] & v[14];
	v[13] = v[20] & v[10];
	v[10] = v[26] & v[8];
	v[8] = v[12] & v[11];
	v[11] = v[13] ^ v[10];
	v[12] = v[3] ^ v[5];
	v[5] = v[2] ^ v[9];
	v[9] = v[16] ^ v[3];
	v[3] = v[1] ^ v[6];
	v[13] = v[1] ^ v[2];
	v[1] = v[17] ^ v[19];
	v[2] = v[27] ^ v[7];
	v[14] = v[18] ^ v[17];
	v[15] = v[10] ^ v[8];
	v[8] = v[6] ^ v[5];
	v[6] = v[3] ^ v[2];
	v[3] = v[21] ^ v[11];
	v[10] = v[7] ^ v[14];
	v[7] = v[11] ^ v[6];
	v[11] = v[0] ^ v[6];
	v[0] = v[1] ^ v[3];
	v[1] = v[9] ^ v[3];
	v[3] = v[21] ^ v[10];
	v[6] = v[11] ^ v[0];
	v[9] = v[4] ^ v[1];
	v[4] = v[10] ^ v[1];
	v[1] = v[8] ^ ~v[0];
	v[0] = v[5] ^ ~v[7];
	v[5] = v[3] ^ v[6];
	v[7] = v[2] ^ v[9];
	v[2] = v[13] ^ v[9];
	v[8] = v[12] ^ v[6];
	v[6] = v[3] ^ ~v[7];
	v[3] = v[15] ^ ~v[5];
	q[7] = v[4];
	q[6] = v[6];
	q[5] = v[3];
	q[4] = v[7];
	q[3] = v[2];
	q[2] = v[8];
	q[1] = v[1];
	q[0] = v[0];
	mp_crypto_wipe(v, sizeof(v));
}


static void _aria_box(uint32_t q[8], unsigned int kind) {
	if(kind == _ARIA_BOX_S1I)
		_aria_affine(q, _aria_inv_rows, _ARIA_INV_C, _ARIA_LANES);
	else if(kind == _ARIA_BOX_S2I)
		_aria_affine(q, _aria_s2i_rows, _ARIA_S2I_C, _ARIA_LANES);
	_aria_sbox(q);
	if(kind == _ARIA_BOX_S2)
		_aria_affine(q, _aria_s2_rows, _ARIA_S2_C, _ARIA_LANES);
	else if(kind == _ARIA_BOX_S1I || kind == _ARIA_BOX_S2I)
		_aria_affine(q, _aria_inv_rows, _ARIA_INV_C, _ARIA_LANES);
}

/* type2 is the public round parity. Bytes of one box are four lanes. */
static void _aria_subst(uint8_t b[16], int type2) {
	unsigned int g;

	for(g = 0; g < 4u; g++) {
		unsigned int kind = type2 ? ((g + 2u) & 3u) : g;
		uint32_t q[8];
		uint32_t w;

		w = (uint32_t)b[g]
			| ((uint32_t)b[g + 4u] << 8)
			| ((uint32_t)b[g + 8u] << 16)
			| ((uint32_t)b[g + 12u] << 24);
		_aria_split(q, w);
		_aria_box(q, kind);
		w = _aria_join(q);
		b[g] = (uint8_t)w;
		b[g + 4u] = (uint8_t)(w >> 8);
		b[g + 8u] = (uint8_t)(w >> 16);
		b[g + 12u] = (uint8_t)(w >> 24);
		mp_crypto_wipe(q, sizeof(q));
		mp_crypto_wipe(&w, sizeof(w));
	}
}

static void _aria_xor_key(uint8_t x[16], const uint8_t ek[][16], unsigned int rounds, unsigned int r, int inv, int final) {
	uint8_t k[16];
	unsigned int i;
	unsigned int idx = _aria_idx(rounds, r, inv, final);

	_aria_select(k, ek[idx], _aria_mix(r, inv, final));
	for(i = 0; i < 16u; i++)
		x[i] ^= k[i];
	mp_crypto_wipe(k, sizeof(k));
}

static void _aria_expand(uint8_t ek[][16], const uint8_t *key, unsigned int keylen) {
	uint8_t w0[16], w1[16], w2[16], w3[16], kr[16];
	const uint8_t *ck;
	unsigned int i;

	for(i = 0; i < 16u; i++) {
		w0[i] = key[i];
		kr[i] = 0;
	}
	if(keylen > 16u) {
		unsigned int n = keylen - 16u;

		for(i = 0; i < n; i++)
			kr[i] = key[16u + i];
	}
	for(i = 0; i < 16u; i++)
		w1[i] = (uint8_t)(w0[i] ^ _aria_ck(keylen, 0)[i]);
	_aria_subst(w1, 0);
	_aria_diffuse(w1);
	for(i = 0; i < 16u; i++)
		w1[i] ^= kr[i];

	ck = _aria_ck(keylen, 1);
	for(i = 0; i < 16u; i++)
		w2[i] = (uint8_t)(w1[i] ^ ck[i]);
	_aria_subst(w2, 1);
	_aria_diffuse(w2);
	for(i = 0; i < 16u; i++)
		w2[i] ^= w0[i];

	ck = _aria_ck(keylen, 2);
	for(i = 0; i < 16u; i++)
		w3[i] = (uint8_t)(w2[i] ^ ck[i]);
	_aria_subst(w3, 0);
	_aria_diffuse(w3);
	for(i = 0; i < 16u; i++)
		w3[i] ^= w1[i];

	_aria_ek_all(ek, w0, w1, w2, w3);
	mp_crypto_wipe(w0, sizeof(w0));
	mp_crypto_wipe(w1, sizeof(w1));
	mp_crypto_wipe(w2, sizeof(w2));
	mp_crypto_wipe(w3, sizeof(w3));
	mp_crypto_wipe(kr, sizeof(kr));
}

static void _aria_crypt(const uint8_t ek[][16], unsigned int rounds, const uint8_t *in, uint8_t *out, int inv) {
	uint8_t x[16];
	unsigned int r, i;

	for(i = 0; i < 16u; i++)
		x[i] = in[i];
	for(r = 0; r < rounds; r++) {
		_aria_xor_key(x, ek, rounds, r, inv, 0);
		_aria_subst(x, (int)(r & 1u));
		if(r + 1u < rounds)
			_aria_diffuse(x);
	}
	_aria_xor_key(x, ek, rounds, 0, inv, 1);
	for(i = 0; i < 16u; i++)
		out[i] = x[i];
	mp_crypto_wipe(x, sizeof(x));
}
#endif /* !MP_CRYPTO_SCA */

#ifdef MP_CRYPTO_SCA
#include "aria_sca.c"
#endif

/**
 * @brief Start an ARIA context
 *
 * @param[in] ctx Uninitialised context, or one already started
 * @param[in] key 16, 24 or 32 key bytes
 * @param[in] keylen Length of key
 * @return TRUE when the key is accepted
 */
mp_ret_t mp_crypto_aria_init(mp_crypto_aria_t *ctx, const void *key, unsigned int keylen) {
	unsigned int rounds = _aria_rounds_of(keylen);

	if(!ctx || !key || !rounds)
		return(FALSE);
	mp_crypto_wipe(ctx, sizeof(*ctx));
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_mask_rng_t rng;

		if(mp_crypto_mask_start(&rng) != TRUE) {
			mp_crypto_wipe(ctx, sizeof(*ctx));
			return(FALSE);
		}
		_aria_expand_sca(ctx, (const uint8_t *)key, keylen, &rng);
		mp_crypto_mask_stop(&rng);
	}
#else
	_aria_expand(ctx->ek, (const uint8_t *)key, keylen);
#endif
	ctx->rounds = rounds;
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
unsigned int mp_crypto_aria_update_block(mp_crypto_aria_t *ctx, const void *in, unsigned int inlen, uint8_t *out) {
	if(!ctx || !ctx->rounds || !in || !out || inlen != MP_CRYPTO_ARIA_BLOCK)
		return(0);
#ifdef MP_CRYPTO_SCA
	return(_aria_pub(ctx, in, out, 0));
#else
	_aria_crypt(ctx->ek, ctx->rounds, (const uint8_t *)in, out, 0);
	return(MP_CRYPTO_ARIA_BLOCK);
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
unsigned int mp_crypto_aria_update_block_inv(mp_crypto_aria_t *ctx, const void *in, unsigned int inlen, uint8_t *out) {
	if(!ctx || !ctx->rounds || !in || !out || inlen != MP_CRYPTO_ARIA_BLOCK)
		return(0);
#ifdef MP_CRYPTO_SCA
	return(_aria_pub(ctx, in, out, 1));
#else
	_aria_crypt(ctx->ek, ctx->rounds, (const uint8_t *)in, out, 1);
	return(MP_CRYPTO_ARIA_BLOCK);
#endif
}

/**
 * @brief Drop an ARIA context
 *
 * @param[in] ctx Started context, or NULL
 */
void mp_crypto_aria_free(mp_crypto_aria_t *ctx) {
	if(!ctx)
		return;
	mp_crypto_wipe(ctx, sizeof(*ctx));
}

/**@}*/

#endif
