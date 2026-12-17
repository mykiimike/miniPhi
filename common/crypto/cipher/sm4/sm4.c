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

#ifdef SUPPORT_COMMON_CRYPTO_CIPHER_SM4

#include "sm4.h"
#include <crypto/ct.h>
#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonSm4 SM4

@ingroup mpCommon

@brief SM4 block cipher (GB/T 32907-2016), one block at a time

128-bit key, 128-bit block, 32 rounds. The caller owns the context.
Decryption is the same round function with the round keys reversed, so
there is no inverse S-box.

The S-box is not a table and is not indexed by a secret, including in
the key schedule. GB/T 32907 defines it as an affine conjugate of
inversion in GF(2^8) / (x^8 + x^7 + x^6 + x^5 + x^4 + x^2 + 1). That
field is isomorphic to the AES field, so the nonlinear core is the
Boyar-Peralta circuit already used for AES in this tree (XOR and AND
only, 32 ANDs). Two fixed GF(2) affines, the same for every byte, fold
in the field isomorphism and the SM4 affine

	A(x) = x ^ rotl(x,1) ^ rotl(x,3) ^ rotl(x,6) ^ rotl(x,7) ^ 0xD3

so that S = post o S_aes o pre matches the GB/T table on every byte.
The constants are public. Four bytes of one 32-bit word occupy four
lanes of the same circuit. L and L' are rotations and xors. FK and CK
are public; CK_i,j = (4*i + j) * 7 mod 256.

With MP_CRYPTO_SCA the schedule and both directions stay in Boolean
shares. Linear steps run share by share, the affine constant hits share
0, and each AND is mp_crypto_mask_and. The public block is opened only
at the end of mp_crypto_sm4_update_block() / _inv(). Init and each block
fail closed when mask entropy is missing; they do not run the plain
cipher. Rounds depend on each other, so they are not shuffled.

@{
*/

#define _SM4_LANES 0xFu
#define _SM4_PRE_C 0x3Eu
#define _SM4_POST_C 0x6Cu

/* Output bit i is the parity of input bits selected by row i, then XOR c. */
static const uint8_t _sm4_pre_rows[8] = {
	0x4c, 0x28, 0x7d, 0xb9, 0x1a, 0x22, 0x50, 0x5d
};
static const uint8_t _sm4_post_rows[8] = {
	0x48, 0x0e, 0x4c, 0x47, 0x65, 0x1d, 0xba, 0xd3
};

static const uint32_t _sm4_fk[4] = {
	0xa3b1bac6u, 0x56aa3350u, 0x677d9197u, 0xb27022dcu
};

/* Public round index. CK byte j is (4*i+j)*7 mod 256, big-endian. */
static uint32_t _sm4_ck(unsigned int i) {
	uint32_t w = 0;
	unsigned int j;

	for(j = 0; j < 4u; j++) {
		unsigned int n = (i << 2) + j;
		unsigned int b = (n << 2) + (n << 1) + n;

		w = (w << 8) | (b & 0xffu);
	}
	return(w);
}

static uint32_t _sm4_be(const uint8_t *p) {
	return(((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3]);
}

static void _sm4_put(uint8_t *p, uint32_t w) {
	p[0] = (uint8_t)(w >> 24);
	p[1] = (uint8_t)(w >> 16);
	p[2] = (uint8_t)(w >> 8);
	p[3] = (uint8_t)w;
}

static uint32_t _sm4_l(uint32_t b) {
	return(b
		^ ((b << 2) | (b >> 30))
		^ ((b << 10) | (b >> 22))
		^ ((b << 18) | (b >> 14))
		^ ((b << 24) | (b >> 8)));
}

static uint32_t _sm4_lp(uint32_t b) {
	return(b ^ ((b << 13) | (b >> 19)) ^ ((b << 23) | (b >> 9)));
}

/* Lane 0 is the least significant byte. Bits of one lane never mix. */
static void _sm4_split(uint32_t q[8], uint32_t w) {
	unsigned int k;

	for(k = 0; k < 8u; k++) {
		uint32_t s = w >> k;

		q[k] = (s & 1u)
			| ((s & 0x100u) >> 7)
			| ((s & 0x10000u) >> 14)
			| ((s & 0x1000000u) >> 21);
	}
}

static uint32_t _sm4_join(const uint32_t q[8]) {
	uint32_t w = 0;
	unsigned int k, lane;

	for(k = 0; k < 8u; k++) {
		uint32_t p = q[k] & _SM4_LANES;

		for(lane = 0; lane < 4u; lane++)
			w |= ((p >> lane) & 1u) << (8u * lane + k);
	}
	return(w);
}

/* rows and c are the public affine. lanes is 0xF for the four bytes. */
static void _sm4_affine(uint32_t q[8], const uint8_t rows[8], uint8_t c, uint32_t lanes) {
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

#ifndef MP_CRYPTO_SCA
/* Boyar and Peralta, 2009, the AES nonlinear core. q[0] is the low
 * bit of each byte. Dead gates reuse the same 30 words, wiped on return.
 * Only the low four lanes are live; the circuit is bitwise, so the
 * other lanes do not affect them.
 */
__attribute__((noinline))
static void _sm4_aes_sbox(uint32_t *q) {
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

static uint32_t _sm4_tau(uint32_t w) {
	uint32_t q[8];

	_sm4_split(q, w);
	_sm4_affine(q, _sm4_pre_rows, _SM4_PRE_C, _SM4_LANES);
	_sm4_aes_sbox(q);
	_sm4_affine(q, _sm4_post_rows, _SM4_POST_C, _SM4_LANES);
	w = _sm4_join(q);
	mp_crypto_wipe(q, sizeof(q));
	return(w);
}

static void _sm4_expand(uint32_t *rk, const uint8_t *key) {
	uint32_t k[4];
	uint32_t t;
	unsigned int i;

	for(i = 0; i < 4u; i++)
		k[i] = _sm4_be(key + 4u * i) ^ _sm4_fk[i];
	for(i = 0; i < MP_CRYPTO_SM4_ROUNDS; i++) {
		t = k[0] ^ _sm4_lp(_sm4_tau(k[1] ^ k[2] ^ k[3] ^ _sm4_ck(i)));
		rk[i] = t;
		k[0] = k[1];
		k[1] = k[2];
		k[2] = k[3];
		k[3] = t;
	}
	mp_crypto_wipe(k, sizeof(k));
	mp_crypto_wipe(&t, sizeof(t));
}

static void _sm4_crypt(const uint32_t *rk, const uint8_t *in, uint8_t *out, int inv) {
	uint32_t x[4];
	uint32_t t;
	unsigned int r, i;

	for(i = 0; i < 4u; i++)
		x[i] = _sm4_be(in + 4u * i);
	for(r = 0; r < MP_CRYPTO_SM4_ROUNDS; r++) {
		uint32_t key = inv ? rk[MP_CRYPTO_SM4_ROUNDS - 1u - r] : rk[r];

		t = x[0] ^ _sm4_l(_sm4_tau(x[1] ^ x[2] ^ x[3] ^ key));
		x[0] = x[1];
		x[1] = x[2];
		x[2] = x[3];
		x[3] = t;
	}
	_sm4_put(out, x[3]);
	_sm4_put(out + 4, x[2]);
	_sm4_put(out + 8, x[1]);
	_sm4_put(out + 12, x[0]);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(&t, sizeof(t));
}
#endif

#ifdef MP_CRYPTO_SCA
#include "sm4_sca.c"
#endif

/**
 * @brief Start an SM4 context
 *
 * @param[in] ctx Uninitialised context, or one already started
 * @param[in] key 16 key bytes
 * @param[in] keylen Length of key
 * @return TRUE when the key is accepted
 */
mp_ret_t mp_crypto_sm4_init(mp_crypto_sm4_t *ctx, const void *key, unsigned int keylen) {
	if(!ctx || !key || keylen != MP_CRYPTO_SM4_KEY)
		return(FALSE);
	mp_crypto_wipe(ctx, sizeof(*ctx));
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_mask_rng_t rng;

		if(mp_crypto_mask_start(&rng) != TRUE) {
			mp_crypto_wipe(ctx, sizeof(*ctx));
			return(FALSE);
		}
		_sm4_expand_sca(ctx, (const uint8_t *)key, &rng);
		mp_crypto_mask_stop(&rng);
	}
#else
	_sm4_expand(ctx->rk, (const uint8_t *)key);
#endif
	ctx->rounds = MP_CRYPTO_SM4_ROUNDS;
	return(TRUE);
}

/**
 * @brief Encrypt one block
 *
 * @param[in] ctx Started context
 * @param[in] in 16 bytes
 * @param[in] inlen Must be 16
 * @param[out] out 16 bytes
 * @return 16, or 0 and out unchanged
 */
unsigned int mp_crypto_sm4_update_block(mp_crypto_sm4_t *ctx, const void *in, unsigned int inlen, uint8_t *out) {
	if(!ctx || !ctx->rounds || !in || !out || inlen != MP_CRYPTO_SM4_BLOCK)
		return(0);
#ifdef MP_CRYPTO_SCA
	return(_sm4_pub(ctx, in, out, 0));
#else
	_sm4_crypt(ctx->rk, (const uint8_t *)in, out, 0);
	return(MP_CRYPTO_SM4_BLOCK);
#endif
}

/**
 * @brief Decrypt one block
 *
 * @param[in] ctx Started context
 * @param[in] in 16 bytes
 * @param[in] inlen Must be 16
 * @param[out] out 16 bytes
 * @return 16, or 0 and out unchanged
 */
unsigned int mp_crypto_sm4_update_block_inv(mp_crypto_sm4_t *ctx, const void *in, unsigned int inlen, uint8_t *out) {
	if(!ctx || !ctx->rounds || !in || !out || inlen != MP_CRYPTO_SM4_BLOCK)
		return(0);
#ifdef MP_CRYPTO_SCA
	return(_sm4_pub(ctx, in, out, 1));
#else
	_sm4_crypt(ctx->rk, (const uint8_t *)in, out, 1);
	return(MP_CRYPTO_SM4_BLOCK);
#endif
}

/**
 * @brief Drop an SM4 context
 *
 * @param[in] ctx Started context, or NULL
 */
void mp_crypto_sm4_free(mp_crypto_sm4_t *ctx) {
	if(!ctx)
		return;
	mp_crypto_wipe(ctx, sizeof(*ctx));
}

/**@}*/

#endif
