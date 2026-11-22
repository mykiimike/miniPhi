/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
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
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#include <mp.h>

#ifdef SUPPORT_COMMON_CRYPTO_CIPHER_AES

#include "aes.h"
#include <crypto/ct.h>
#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonAes AES

@ingroup mpCommon

@brief AES block cipher (FIPS 197), one block at a time

The caller owns the context, so several blocks can run at once.
The software version below always builds: it is the engine of an MCU
without accelerator, and the fallback of a context the arch refused.

Eight 32-bit words hold two blocks. After the ortho transpose, byte
(row + 4*col) of a block is bit (col + 8*row) of every word, and the
second block is that pattern four bits higher. A call fills the first
block and leaves the second at zero; both lanes take the same gates.
SubBytes is the Boyar and Peralta S-box circuit (2009): XOR and AND
only, so the address stream does not depend on the key or the block.
The inverse S-box is the FIPS 197 inverse affine map, that circuit,
and the inverse affine map again. ShiftRows rotates those bit
positions by a fixed mask, MixColumns is the xtime identity on the
same words, and AddRoundKey is XOR. SubWord in the key schedule goes
through the same circuit. The round count follows the key length,
which is public, so the schedule counter may branch on it. Rcon is
that public counter, doubled in GF(2^8), not a secret index.

@{
*/

#define _AES_ROUNDS128 10
#define _AES_ROUNDS192 12
#define _AES_ROUNDS256 14

static unsigned int _aes_rounds(unsigned int keylen) {
	switch(keylen) {
	case 16:
		return(_AES_ROUNDS128);
	case 24:
		return(_AES_ROUNDS192);
	default:
		return(_AES_ROUNDS256);
	}
}

/* Bit-matrix transpose. Twice is the identity. */
static void _aes_ortho(uint32_t *q) {
#define SWAP(cl, ch, s, x, y) do { \
		uint32_t a = (x); \
		uint32_t b = (y); \
		(x) = (a & (uint32_t)(cl)) | ((b & (uint32_t)(cl)) << (s)); \
		(y) = ((a & (uint32_t)(ch)) >> (s)) | (b & (uint32_t)(ch)); \
	} while(0)
	SWAP(0x55555555u, 0xAAAAAAAAu, 1, q[0], q[1]);
	SWAP(0x55555555u, 0xAAAAAAAAu, 1, q[2], q[3]);
	SWAP(0x55555555u, 0xAAAAAAAAu, 1, q[4], q[5]);
	SWAP(0x55555555u, 0xAAAAAAAAu, 1, q[6], q[7]);
	SWAP(0x33333333u, 0xCCCCCCCCu, 2, q[0], q[2]);
	SWAP(0x33333333u, 0xCCCCCCCCu, 2, q[1], q[3]);
	SWAP(0x33333333u, 0xCCCCCCCCu, 2, q[4], q[6]);
	SWAP(0x33333333u, 0xCCCCCCCCu, 2, q[5], q[7]);
	SWAP(0x0F0F0F0Fu, 0xF0F0F0F0u, 4, q[0], q[4]);
	SWAP(0x0F0F0F0Fu, 0xF0F0F0F0u, 4, q[1], q[5]);
	SWAP(0x0F0F0F0Fu, 0xF0F0F0F0u, 4, q[2], q[6]);
	SWAP(0x0F0F0F0Fu, 0xF0F0F0F0u, 4, q[3], q[7]);
#undef SWAP
}

/*
 * Bitsliced S-box: Boyar and Peralta, 2009. v[0] is the high bit of
 * each byte (q[7]). Dead gates reuse the same 30 words, wiped on return.
 */
__attribute__((noinline))
static void _aes_sbox(uint32_t *q) {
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

#ifndef MP_CRYPTO_SCA
static void _aes_inv_affine(uint32_t *q) {
	uint32_t a[8];
	unsigned int i;

	for(i = 0; i < 8; i++)
		a[i] = q[i];
	q[7] = a[1] ^ a[4] ^ a[6];
	q[6] = a[0] ^ a[3] ^ a[5];
	q[5] = a[7] ^ a[2] ^ a[4];
	q[4] = a[6] ^ a[1] ^ a[3];
	q[3] = a[5] ^ a[0] ^ a[2];
	q[2] = a[4] ^ a[7] ^ a[1] ^ ~0u;
	q[1] = a[3] ^ a[6] ^ a[0];
	q[0] = a[2] ^ a[5] ^ a[7] ^ ~0u;
	mp_crypto_wipe(a, sizeof(a));
}

static void _aes_inv_sbox(uint32_t *q) {
	_aes_inv_affine(q);
	_aes_sbox(q);
	_aes_inv_affine(q);
}
#endif /* !MP_CRYPTO_SCA */

static void _aes_load(uint32_t q[8], const uint8_t *in) {
	unsigned int i;

	for(i = 0; i < 8; i++)
		q[i] = 0;
	for(i = 0; i < 4; i++)
		q[i] = (uint32_t)in[4 * i]
			| ((uint32_t)in[4 * i + 1] << 8)
			| ((uint32_t)in[4 * i + 2] << 16)
			| ((uint32_t)in[4 * i + 3] << 24);
	_aes_ortho(q);
}

static void _aes_store(uint8_t *out, uint32_t q[8]) {
	unsigned int i;

	_aes_ortho(q);
	for(i = 0; i < 4; i++) {
		uint32_t w = q[i];

		out[4 * i] = (uint8_t)w;
		out[4 * i + 1] = (uint8_t)(w >> 8);
		out[4 * i + 2] = (uint8_t)(w >> 16);
		out[4 * i + 3] = (uint8_t)(w >> 24);
	}
}

static uint32_t _aes_rot8(uint32_t x) {
	return((x >> 8) | (x << 24));
}

static uint32_t _aes_rot16(uint32_t x) {
	return((x >> 16) | (x << 16));
}

/* Row r of a column moves r places. Bits of one row are a nibble, eight apart. */
static void _aes_shift(uint32_t q[8]) {
	unsigned int i;

	for(i = 0; i < 8; i++) {
		uint32_t x = q[i];

		q[i] = (x & 0x000000FFu)
			| ((x & 0x0000EE00u) >> 1) | ((x & 0x00001100u) << 3)
			| ((x & 0x00CC0000u) >> 2) | ((x & 0x00330000u) << 2)
			| ((x & 0x77000000u) << 1) | ((x & 0x88000000u) >> 3);
	}
}

static void _aes_inv_shift(uint32_t q[8]) {
	unsigned int i;

	for(i = 0; i < 8; i++) {
		uint32_t x = q[i];

		q[i] = (x & 0x000000FFu)
			| ((x & 0x00007700u) << 1) | ((x & 0x00008800u) >> 3)
			| ((x & 0x00CC0000u) >> 2) | ((x & 0x00330000u) << 2)
			| ((x & 0xEE000000u) >> 1) | ((x & 0x11000000u) << 3);
	}
}

static void _aes_mix(uint32_t q[8]) {
	uint32_t u[16];
	unsigned int i;

	for(i = 0; i < 8; i++) {
		u[i] = q[i];
		u[8 + i] = _aes_rot8(q[i]);
	}
	q[0] = u[7] ^ u[15] ^ u[8] ^ _aes_rot16(u[0] ^ u[8]);
	q[1] = u[0] ^ u[8] ^ u[7] ^ u[15] ^ u[9] ^ _aes_rot16(u[1] ^ u[9]);
	q[2] = u[1] ^ u[9] ^ u[10] ^ _aes_rot16(u[2] ^ u[10]);
	q[3] = u[2] ^ u[10] ^ u[7] ^ u[15] ^ u[11] ^ _aes_rot16(u[3] ^ u[11]);
	q[4] = u[3] ^ u[11] ^ u[7] ^ u[15] ^ u[12] ^ _aes_rot16(u[4] ^ u[12]);
	q[5] = u[4] ^ u[12] ^ u[13] ^ _aes_rot16(u[5] ^ u[13]);
	q[6] = u[5] ^ u[13] ^ u[14] ^ _aes_rot16(u[6] ^ u[14]);
	q[7] = u[6] ^ u[14] ^ u[15] ^ _aes_rot16(u[7] ^ u[15]);
	mp_crypto_wipe(u, sizeof(u));
}

/* InvMixColumns = MixColumns after multiplying the column by {04} on the pairs. */
static void _aes_inv_mix(uint32_t q[8]) {
	uint32_t z[8];
	unsigned int i;

	for(i = 0; i < 8; i++)
		z[i] = q[i] ^ _aes_rot16(q[i]);
	{
		uint32_t x7 = z[7];

		z[7] = z[6];
		z[6] = z[5];
		z[5] = z[4];
		z[4] = z[3] ^ x7;
		z[3] = z[2] ^ x7;
		z[2] = z[1];
		z[1] = z[0] ^ x7;
		z[0] = x7;
	}
	{
		uint32_t x7 = z[7];

		z[7] = z[6];
		z[6] = z[5];
		z[5] = z[4];
		z[4] = z[3] ^ x7;
		z[3] = z[2] ^ x7;
		z[2] = z[1];
		z[1] = z[0] ^ x7;
		z[0] = x7;
	}
	for(i = 0; i < 8; i++)
		q[i] ^= z[i];
	mp_crypto_wipe(z, sizeof(z));
	_aes_mix(q);
}

static void _aes_add(uint32_t q[8], const uint32_t *rk) {
	uint32_t k[8];
	unsigned int c;

	for(c = 0; c < 8; c++)
		k[c] = 0;
	for(c = 0; c < 4; c++) {
		uint32_t w = rk[c];

		k[c] = (w >> 24)
			| ((w >> 8) & 0x0000FF00u)
			| ((w << 8) & 0x00FF0000u)
			| (w << 24);
	}
	_aes_ortho(k);
	for(c = 0; c < 8; c++)
		q[c] ^= k[c];
	mp_crypto_wipe(k, sizeof(k));
}

static uint32_t _aes_rotword(uint32_t w) {
	return((w << 8) | (w >> 24));
}

static uint32_t _aes_subword(uint32_t w) {
	uint32_t q[8];
	uint32_t o;
	unsigned int i;

	for(i = 0; i < 8; i++)
		q[i] = 0;
	q[0] = (w >> 24)
		| ((w >> 8) & 0x0000FF00u)
		| ((w << 8) & 0x00FF0000u)
		| (w << 24);
	_aes_ortho(q);
	_aes_sbox(q);
	_aes_ortho(q);
	o = (q[0] << 24)
		| ((q[0] << 8) & 0x00FF0000u)
		| ((q[0] >> 8) & 0x0000FF00u)
		| (q[0] >> 24);
	mp_crypto_wipe(q, sizeof(q));
	return(o);
}

/* rcon[n] = x^n in GF(2^8). n is the public schedule counter. */
static uint32_t _aes_rcon(unsigned int n) {
	uint32_t r = 1;
	unsigned int i;

	for(i = 0; i < n; i++) {
		uint32_t hi = r >> 7;

		r = ((r << 1) & 0xFFu) ^ (0x1Bu & (0u - hi));
	}
	return(r);
}

/* The plain schedule into w, (rounds + 1) * 4 words */
static void _aes_expand(uint32_t *w, unsigned int keylen, const uint8_t *key) {
	unsigned int nk, nr, total, i, since, rc;
	uint32_t tmp = 0;

	switch(keylen) {
	case 16:
		nk = 4;
		break;
	case 24:
		nk = 6;
		break;
	default:
		nk = 8;
		break;
	}
	nr = _aes_rounds(keylen);
	total = (nr + 1u) << 2;
	for(i = 0; i < nk; i++) {
		w[i] = ((uint32_t)key[4 * i] << 24) | ((uint32_t)key[4 * i + 1] << 16)
			| ((uint32_t)key[4 * i + 2] << 8) | (uint32_t)key[4 * i + 3];
	}
	since = 0;
	rc = 0;
	for(i = nk; i < total; i++) {
		tmp = w[i - 1u];
		if(since == 0) {
			tmp = _aes_subword(_aes_rotword(tmp)) ^ (_aes_rcon(rc) << 24);
			rc++;
		}
		else if(nk == 8 && since == 4)
			tmp = _aes_subword(tmp);
		w[i] = w[i - nk] ^ tmp;
		since++;
		if(since == nk)
			since = 0;
	}
	mp_crypto_wipe(&tmp, sizeof(tmp));
}

/* One block on the plain schedule rk */
static void _aes_encrypt(const uint32_t *rk, unsigned int rounds, const void *in, unsigned int inlen, uint8_t *out) {
	uint8_t raw[16];
	uint32_t q[8];
	unsigned int i, r;

	(void)inlen;
	for(i = 0; i < 16u; i++)
		raw[i] = ((const uint8_t *)in)[i];
	_aes_load(q, raw);
	mp_crypto_wipe(raw, sizeof(raw));
	_aes_add(q, &rk[0]);
	for(r = 1; r < rounds; r++) {
		_aes_sbox(q);
		_aes_shift(q);
		_aes_mix(q);
		_aes_add(q, &rk[4u * r]);
	}
	_aes_sbox(q);
	_aes_shift(q);
	_aes_add(q, &rk[4u * rounds]);
	_aes_store(raw, q);
	for(i = 0; i < 16u; i++)
		out[i] = raw[i];
	mp_crypto_wipe(q, sizeof(q));
	mp_crypto_wipe(raw, sizeof(raw));
}

#ifdef MP_CRYPTO_SCA
#include "aes_sca.c"
#endif

/**
 * @brief Start an AES context
 *
 * @param[in] ctx Uninitialised context
 * @param[in] key Key bytes (16, 24 or 32)
 * @param[in] keylen Length of key
 * @return TRUE when the key length is 16, 24 or 32, FALSE otherwise
 */
mp_ret_t mp_crypto_aes_init(mp_crypto_aes_t *ctx, const void *key, unsigned int keylen) {
	if(!ctx || !key)
		return(FALSE);
	switch(keylen) {
	case 16:
	case 24:
	case 32:
		break;
	default:
		return(FALSE);
	}
	mp_crypto_wipe(ctx, sizeof(*ctx));
	ctx->keylen = keylen;
	ctx->rounds = _aes_rounds(keylen);
	/* the schedule exists even on hardware: a block the engine fails runs here */
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_mask_rng_t rng;

		if(mp_crypto_mask_start(&rng) != TRUE) {
			mp_crypto_wipe(ctx, sizeof(*ctx));
			return(FALSE);
		}
		_aes_expand_sca(ctx, (const uint8_t *)key, &rng);
		mp_crypto_mask_stop(&rng);
	}
#else
	_aes_expand(ctx->roundKeys, keylen, (const uint8_t *)key);
#endif
#if defined(MP_ARCH_AES) && (!defined(MP_CRYPTO_SCA) || defined(MP_ARCH_AES_SCA))
	ctx->onHardware = mp_arch_aes_init(&ctx->hw, key, keylen);
#endif
	return(TRUE);
}

/**
 * @brief Encrypt one block
 *
 * @param[in] ctx Started context
 * @param[in] in 16 bytes
 * @param[in] inlen Must be 16
 * @param[out] out 16 bytes
 * @return 16, or 0 when the context was not started or inlen is not 16
 */
unsigned int mp_crypto_aes_update_block(mp_crypto_aes_t *ctx, const void *in, unsigned int inlen, uint8_t *out) {
	if(!ctx || !ctx->rounds || !in || !out || inlen != 16u)
		return(0);
#if defined(MP_ARCH_AES) && (!defined(MP_CRYPTO_SCA) || defined(MP_ARCH_AES_SCA))
	if(ctx->onHardware && mp_arch_aes_update_block(&ctx->hw, in, inlen, out) == YES)
		return(16);
#endif
#ifdef MP_CRYPTO_SCA
	return(_aes_pub(ctx, in, inlen, out, 0));
#else
	_aes_encrypt(ctx->roundKeys, ctx->rounds, in, inlen, out);
	return(16);
#endif
}

/**
 * @brief Decrypt one block
 *
 * @param[in] ctx Started context
 * @param[in] in 16 bytes
 * @param[in] inlen Must be 16
 * @param[out] out 16 bytes
 * @return 16, or 0 when the context was not started or inlen is not 16
 */
unsigned int mp_crypto_aes_update_block_inv(mp_crypto_aes_t *ctx, const void *in, unsigned int inlen, uint8_t *out) {
	if(!ctx || !ctx->rounds || !in || !out || inlen != 16u)
		return(0);
#if defined(MP_ARCH_AES) && (!defined(MP_CRYPTO_SCA) || defined(MP_ARCH_AES_SCA))
	if(ctx->onHardware && mp_arch_aes_update_block_inv(&ctx->hw, in, inlen, out) == YES)
		return(16);
#endif
#ifdef MP_CRYPTO_SCA
	return(_aes_pub(ctx, in, inlen, out, 1));
#else
	uint8_t raw[16];
	uint32_t q[8];
	unsigned int i, r;

	(void)inlen;
	for(i = 0; i < 16u; i++)
		raw[i] = ((const uint8_t *)in)[i];
	_aes_load(q, raw);
	mp_crypto_wipe(raw, sizeof(raw));
	r = ctx->rounds;
	_aes_add(q, &ctx->roundKeys[4u * r]);
	while(r > 1u) {
		r--;
		_aes_inv_shift(q);
		_aes_inv_sbox(q);
		_aes_add(q, &ctx->roundKeys[4u * r]);
		_aes_inv_mix(q);
	}
	_aes_inv_shift(q);
	_aes_inv_sbox(q);
	_aes_add(q, &ctx->roundKeys[0]);
	_aes_store(raw, q);
	for(i = 0; i < 16u; i++)
		out[i] = raw[i];
	mp_crypto_wipe(q, sizeof(q));
	mp_crypto_wipe(raw, sizeof(raw));
	return(16);
#endif
}

/**
 * @brief Drop an AES context
 *
 * @param[in] ctx Started context (or NULL)
 */
void mp_crypto_aes_free(mp_crypto_aes_t *ctx) {
	if(!ctx)
		return;
	mp_crypto_wipe(ctx, sizeof(*ctx));
}

#ifdef MP_CRYPTO_SCA
/**
 * @brief Start an unmasked AES context for a public key
 *
 * For a key the protocol publishes (FrodoKEM's seedA): the schedule is
 * plain and the engine is used whenever the arch has one, with or
 * without MP_ARCH_AES_SCA. Never pass a secret key.
 *
 * @param[in] ctx Uninitialised context
 * @param[in] key Public key bytes (16, 24 or 32)
 * @param[in] keylen Length of key
 * @return TRUE when the key length is 16, 24 or 32, FALSE otherwise
 */
mp_ret_t mp_crypto_aes_public_init(mp_crypto_aes_public_t *ctx, const void *key, unsigned int keylen) {
	if(!ctx || !key)
		return(FALSE);
	switch(keylen) {
	case 16:
	case 24:
	case 32:
		break;
	default:
		return(FALSE);
	}
	mp_crypto_wipe(ctx, sizeof(*ctx));
	ctx->keylen = keylen;
	ctx->rounds = _aes_rounds(keylen);
	_aes_expand(ctx->roundKeys, keylen, (const uint8_t *)key);
#ifdef MP_ARCH_AES
	ctx->onHardware = mp_arch_aes_init(&ctx->hw, key, keylen);
#endif
	return(TRUE);
}

/**
 * @brief Encrypt one block under a public key
 *
 * @param[in] ctx Started context
 * @param[in] in 16 bytes
 * @param[in] inlen Must be 16
 * @param[out] out 16 bytes
 * @return 16, or 0 when the context was not started or inlen is not 16
 */
unsigned int mp_crypto_aes_public_update_block(mp_crypto_aes_public_t *ctx, const void *in, unsigned int inlen, uint8_t *out) {
	if(!ctx || !ctx->rounds || !in || !out || inlen != 16u)
		return(0);
#ifdef MP_ARCH_AES
	if(ctx->onHardware && mp_arch_aes_update_block(&ctx->hw, in, inlen, out) == YES)
		return(16);
#endif
	_aes_encrypt(ctx->roundKeys, ctx->rounds, in, inlen, out);
	return(16);
}

/**
 * @brief Drop a public-key AES context
 *
 * @param[in] ctx Started context (or NULL)
 */
void mp_crypto_aes_public_free(mp_crypto_aes_public_t *ctx) {
	if(!ctx)
		return;
	mp_crypto_wipe(ctx, sizeof(*ctx));
}
#endif

#if defined(SUPPORT_COMMON_CRYPTO_SELFTEST) && defined(MP_ARCH_AES)
mp_ret_t mp_crypto_aes_soft_init(mp_crypto_aes_t *ctx, const void *key, unsigned int keylen) {
	if(!ctx || !key)
		return(FALSE);
	switch(keylen) {
	case 16:
	case 24:
	case 32:
		break;
	default:
		return(FALSE);
	}
	mp_crypto_wipe(ctx, sizeof(*ctx));
	ctx->keylen = keylen;
	ctx->onHardware = NO;
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_mask_rng_t rng;

		if(mp_crypto_mask_start(&rng) != TRUE) {
			mp_crypto_wipe(ctx, sizeof(*ctx));
			return(FALSE);
		}
		_aes_expand_sca(ctx, (const uint8_t *)key, &rng);
		mp_crypto_mask_stop(&rng);
	}
#else
	_aes_expand(ctx->roundKeys, keylen, (const uint8_t *)key);
#endif
	return(TRUE);
}
#endif

/**@}*/

#endif
