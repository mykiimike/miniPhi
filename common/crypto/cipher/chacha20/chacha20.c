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
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301  USA       *
 *                                                                         *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */
#include <mp.h>

#ifdef SUPPORT_COMMON_CRYPTO_CIPHER_CHACHA20

#include "chacha20.h"
#include <crypto/ct.h>
#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif
#include <string.h>

/**
@defgroup mpCommonChacha20 ChaCha20

@ingroup mpCommon

@brief ChaCha20 stream cipher (RFC 8439)

A 256-bit key, 96-bit nonce, 20-round ARX (add-rotate-xor) stream cipher.
No table, no S-box: every step is adds, rotates and xors on 32-bit words,
so the cipher is constant time by construction, including the key
schedule (there is none: the key is loaded directly into the state).

The keystream is buffered: mp_crypto_chacha20_update_block() XORs any length
with the running keystream and refills the 64-byte block as needed.

With MP_CRYPTO_SCA the key is stored as Boolean shares and refreshed on
every update. Counter, nonce and constants enter a block as (word, 0).
The 16-word state stays shared through all 20 rounds: each addition is
mp_crypto_mask_add, and each xor and rotation runs on one share. The
keystream shares are recombined only in the xor that writes the caller's
buffer, because that buffer is the ciphertext or the plaintext. One mask
generator serves the whole update. No entropy means the update writes
nothing and the init does not keep the key.

@{
*/

#ifndef MP_CRYPTO_SCA

#define _ROTL32(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

static void _chacha20_qr(uint32_t *s, int a, int b, int c, int d) {
	s[a] += s[b]; s[d] ^= s[a]; s[d] = _ROTL32(s[d], 16);
	s[c] += s[d]; s[b] ^= s[c]; s[b] = _ROTL32(s[b], 12);
	s[a] += s[b]; s[d] ^= s[a]; s[d] = _ROTL32(s[d], 8);
	s[c] += s[d]; s[b] ^= s[c]; s[b] = _ROTL32(s[b], 7);
}

/* 20 rounds (10 double rounds) on a 16-word state, then add the input */
static void _chacha20_block(const uint32_t *in, uint32_t *out) {
	uint32_t x[16];
	for(int i = 0; i < 16; i++)
		x[i] = in[i];
	for(int i = 0; i < 10; i++) {
		/* column rounds */
		_chacha20_qr(x, 0, 4, 8, 12);
		_chacha20_qr(x, 1, 5, 9, 13);
		_chacha20_qr(x, 2, 6, 10, 14);
		_chacha20_qr(x, 3, 7, 11, 15);
		/* diagonal rounds */
		_chacha20_qr(x, 0, 5, 10, 15);
		_chacha20_qr(x, 1, 6, 11, 12);
		_chacha20_qr(x, 2, 7, 8, 13);
		_chacha20_qr(x, 3, 4, 9, 14);
	}
	for(int i = 0; i < 16; i++)
		out[i] = x[i] + in[i];
	mp_crypto_wipe(x, sizeof(x));
}

#endif /* !MP_CRYPTO_SCA */

static uint32_t _le32(const uint8_t *p) {
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

#ifndef MP_CRYPTO_SCA

static void _le32_put(uint8_t *p, uint32_t v) {
	p[0] = (uint8_t)(v); p[1] = (uint8_t)(v >> 8);
	p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

/* build the 16-word input state and run one block, writing 64 keystream bytes */
static void _chacha20_keystream(mp_crypto_chacha20_t *ctx, uint8_t *ks) {
	static const uint32_t c[4] = {0x61707865, 0x3320646e, 0x79622d32, 0x6b206574};
	uint32_t in[16], out[16];
	in[0] = c[0]; in[1] = c[1]; in[2] = c[2]; in[3] = c[3];
	for(int i = 0; i < 8; i++)
		in[4 + i] = _le32(ctx->key + 4 * i);
	in[12] = ctx->counter;
	in[13] = _le32(ctx->nonce);
	in[14] = _le32(ctx->nonce + 4);
	in[15] = _le32(ctx->nonce + 8);
	_chacha20_block(in, out);
	for(int i = 0; i < 16; i++)
		_le32_put(ks + 4 * i, out[i]);
	mp_crypto_wipe(in, sizeof(in));
	mp_crypto_wipe(out, sizeof(out));
}

#else

static void _chacha20_xor(uint32_t x[2], const uint32_t y[2]) {
	x[0] = mp_ct_barrier(x[0] ^ y[0]);
	x[1] = mp_ct_barrier(x[1] ^ y[1]);
}

static void _chacha20_rotl(uint32_t x[2], unsigned int n) {
	uint32_t a = x[0];
	uint32_t b = x[1];

	x[0] = mp_ct_barrier((a << n) | (a >> (32u - n)));
	x[1] = mp_ct_barrier((b << n) | (b >> (32u - n)));
}

/* one quarter round; a, b, c, d name state words, each a share pair */
static void _chacha20_qr(mp_crypto_mask_rng_t *rng, uint32_t s[][2], int a, int b, int c, int d) {
	mp_crypto_mask_add(rng, s[a], s[a], s[b]);
	_chacha20_xor(s[d], s[a]);
	_chacha20_rotl(s[d], 16);
	mp_crypto_mask_add(rng, s[c], s[c], s[d]);
	_chacha20_xor(s[b], s[c]);
	_chacha20_rotl(s[b], 12);
	mp_crypto_mask_add(rng, s[a], s[a], s[b]);
	_chacha20_xor(s[d], s[a]);
	_chacha20_rotl(s[d], 8);
	mp_crypto_mask_add(rng, s[c], s[c], s[d]);
	_chacha20_xor(s[b], s[c]);
	_chacha20_rotl(s[b], 7);
	MP_CRYPTO_MASK_PROBE(s[d][0]);
}

/* 20 rounds on Boolean shares. Counter, nonce and constants are (word, 0). */
static void _chacha20_keystream(mp_crypto_chacha20_t *ctx, mp_crypto_mask_rng_t *rng) {
	static const uint32_t c[4] = {0x61707865u, 0x3320646eu, 0x79622d32u, 0x6b206574u};
	uint32_t in[16][2];
	uint32_t x[16][2];
	int i;
	int r;

	for(i = 0; i < 4; i++) {
		in[i][0] = c[i];
		in[i][1] = 0;
	}
	for(i = 0; i < 8; i++) {
		mp_crypto_mask_refresh(rng, ctx->key[i]);
		in[4 + i][0] = ctx->key[i][0];
		in[4 + i][1] = ctx->key[i][1];
		MP_CRYPTO_MASK_PROBE(ctx->key[i][0]);
	}
	in[12][0] = ctx->counter;
	in[12][1] = 0;
	in[13][0] = _le32(ctx->nonce);
	in[13][1] = 0;
	in[14][0] = _le32(ctx->nonce + 4);
	in[14][1] = 0;
	in[15][0] = _le32(ctx->nonce + 8);
	in[15][1] = 0;
	for(i = 0; i < 16; i++) {
		x[i][0] = in[i][0];
		x[i][1] = in[i][1];
	}
	for(r = 0; r < 10; r++) {
		_chacha20_qr(rng, x, 0, 4, 8, 12);
		_chacha20_qr(rng, x, 1, 5, 9, 13);
		_chacha20_qr(rng, x, 2, 6, 10, 14);
		_chacha20_qr(rng, x, 3, 7, 11, 15);
		_chacha20_qr(rng, x, 0, 5, 10, 15);
		_chacha20_qr(rng, x, 1, 6, 11, 12);
		_chacha20_qr(rng, x, 2, 7, 8, 13);
		_chacha20_qr(rng, x, 3, 4, 9, 14);
	}
	for(i = 0; i < 16; i++)
		mp_crypto_mask_add(rng, ctx->ks[i], x[i], in[i]);
	mp_crypto_wipe(in, sizeof(in));
	mp_crypto_wipe(x, sizeof(x));
}

/* one keystream byte. The word is recombined here and wiped before return. */
static uint8_t _chacha20_ks_byte(mp_crypto_chacha20_t *ctx, unsigned int idx) {
	unsigned int wi = idx >> 2;
	unsigned int sh = (idx & 3u) << 3;
	uint32_t w;
	uint8_t b;

	w = mp_ct_barrier(ctx->ks[wi][0]) ^ mp_ct_barrier(ctx->ks[wi][1]);
	b = (uint8_t)(w >> sh);
	mp_crypto_wipe(&w, sizeof(w));
	if((idx & 3u) == 3u)
		mp_crypto_wipe(ctx->ks[wi], sizeof(ctx->ks[wi]));
	return(b);
}

static mp_ret_t _chacha20_share_key(mp_crypto_chacha20_t *ctx, const uint8_t *key) {
	mp_crypto_mask_rng_t rng;
	int i;

	if(mp_crypto_mask_start(&rng) != TRUE) {
		mp_crypto_wipe(ctx, sizeof(*ctx));
		return(FALSE);
	}
	for(i = 0; i < 8; i++) {
		uint32_t w = _le32(key + 4 * i);

		ctx->key[i][0] = mp_crypto_mask_word(&rng);
		ctx->key[i][1] = mp_ct_barrier(w ^ ctx->key[i][0]);
		MP_CRYPTO_MASK_PROBE(ctx->key[i][0]);
		mp_crypto_wipe(&w, sizeof(w));
	}
	mp_crypto_mask_stop(&rng);
	return(TRUE);
}

#endif

/**
 * @brief Start a ChaCha20 context
 *
 * @param[in] ctx Uninitialised context
 * @param[in] key 32 bytes
 * @param[in] keylen Must be 32
 * @return TRUE when the key length is 32, FALSE otherwise. With
 * MP_CRYPTO_SCA, FALSE when the mask generator has no entropy; the
 * context is then wiped and holds no key.
 */
mp_ret_t mp_crypto_chacha20_init(mp_crypto_chacha20_t *ctx, const void *key, unsigned int keylen) {
	if(!ctx || !key)
		return(FALSE);
	if(keylen != MP_CRYPTO_CHACHA20_KEY)
		return(FALSE);
	mp_crypto_wipe(ctx, sizeof(*ctx));
#ifdef MP_CRYPTO_SCA
	if(_chacha20_share_key(ctx, key) != TRUE)
		return(FALSE);
	ctx->ready = 1;
#else
	memcpy(ctx->key, key, MP_CRYPTO_CHACHA20_KEY);
#endif
	ctx->counter = 0;
	ctx->ksLeft = 0;
	return(TRUE);
}

/**
 * @brief Set the 96-bit nonce
 *
 * @param[in] ctx Started context
 * @param[in] nonce 12 bytes
 * @param[in] noncelen Must be 12
 */
void mp_crypto_chacha20_set_nonce(mp_crypto_chacha20_t *ctx, const void *nonce, unsigned int noncelen) {
	if(!ctx || !nonce || noncelen != MP_CRYPTO_CHACHA20_NONCE)
		return;
	memcpy(ctx->nonce, nonce, MP_CRYPTO_CHACHA20_NONCE);
	ctx->ksLeft = 0;
#ifdef MP_CRYPTO_SCA
	mp_crypto_wipe(ctx->ks, sizeof(ctx->ks));
#endif
}

/**
 * @brief Set the 32-bit block counter
 *
 * @param[in] ctx Started context
 * @param[in] counter Block counter (1 for RFC 8439 data, 0 for the AEAD key)
 */
void mp_crypto_chacha20_set_counter(mp_crypto_chacha20_t *ctx, uint32_t counter) {
	if(!ctx)
		return;
	ctx->counter = counter;
	ctx->ksLeft = 0;
	ctx->stop = 0;
#ifdef MP_CRYPTO_SCA
	mp_crypto_wipe(ctx->ks, sizeof(ctx->ks));
#endif
}

/**
 * @brief XOR the input with the keystream (encrypt = decrypt)
 *
 * @param[in] ctx Started context
 * @param[in] in Any length
 * @param[in] inlen Bytes to take from in
 * @param[out] out At least inlen bytes
 * @return Bytes written, or 0 when the block counter would wrap or, with
 * MP_CRYPTO_SCA, when the mask generator has no entropy. out is then
 * untouched. The keystream word is recombined in the xor below because
 * the bytes written here are the caller's ciphertext or plaintext.
 */
unsigned int mp_crypto_chacha20_update_block(mp_crypto_chacha20_t *ctx, const void *in, unsigned int inlen, uint8_t *out) {
	const uint8_t *p;
	uint8_t *o;
	unsigned int n;
	unsigned int k;
	unsigned int fresh;
	unsigned int blocks;
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t rng;
	int i;
#endif

	if(!ctx || (!in && inlen) || (inlen && !out))
		return(0);
#ifdef MP_CRYPTO_SCA
	if(!ctx->ready)
		return(0);
#endif
	fresh = inlen > ctx->ksLeft ? inlen - ctx->ksLeft : 0;
	if(fresh) {
		/* one block per counter, including the value 2^32-1; the next is a reuse */
		unsigned long long room;

		if(ctx->stop)
			return(0);
		/* 64-byte blocks. A shift, so the public length is not divided. */
		blocks = (fresh + (MP_CRYPTO_CHACHA20_BLOCK - 1)) >> 6;
		room = 0x100000000ull - (unsigned long long)ctx->counter;
		if((unsigned long long)blocks > room)
			return(0);
	}
#ifdef MP_CRYPTO_SCA
	/* one generator for this update, including a buffer-only call */
	if(inlen) {
		if(mp_crypto_mask_start(&rng) != TRUE)
			return(0);
		for(i = 0; i < 8; i++)
			mp_crypto_mask_refresh(&rng, ctx->key[i]);
	}
#endif
	p = (const uint8_t *)in;
	o = out;
	n = inlen;
	k = MP_CRYPTO_CHACHA20_BLOCK - ctx->ksLeft;
	while(n--) {
		if(ctx->ksLeft == 0) {
#ifdef MP_CRYPTO_SCA
			_chacha20_keystream(ctx, &rng);
#else
			_chacha20_keystream(ctx, ctx->ks);
#endif
			if(ctx->counter == 0xffffffffu) {
				ctx->stop = 1;
				ctx->counter = 0;
			}
			else
				ctx->counter++;
			ctx->ksLeft = MP_CRYPTO_CHACHA20_BLOCK;
			k = 0;
		}
#ifdef MP_CRYPTO_SCA
		*o++ = *p++ ^ _chacha20_ks_byte(ctx, k++);
#else
		*o++ = *p++ ^ ctx->ks[k++];
#endif
		ctx->ksLeft--;
	}
#ifdef MP_CRYPTO_SCA
	if(inlen)
		mp_crypto_mask_stop(&rng);
#endif
	return(inlen);
}

unsigned int mp_crypto_chacha20_update_block_inv(mp_crypto_chacha20_t *ctx, const void *in, unsigned int inlen, uint8_t *out) {
	return(mp_crypto_chacha20_update_block(ctx, in, inlen, out));
}

/**
 * @brief Drop a ChaCha20 context
 *
 * @param[in] ctx Started context (or NULL)
 */
void mp_crypto_chacha20_free(mp_crypto_chacha20_t *ctx) {
	if(!ctx)
		return;
	mp_crypto_wipe(ctx, sizeof(*ctx));
}

/**@}*/

#endif

