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

#include <mp.h>

#ifdef SUPPORT_COMMON_CRYPTO_MAC_SIPHASH

#include "siphash.h"
#include <crypto/ct.h>
#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif

/*
 * SipHash-2-4. Under MP_CRYPTO_SCA the key and the four state words are
 * Boolean shares. Each SipRound does four mp_crypto_mask_add64 calls, the
 * same adder keyed BLAKE2b uses. Xor and rotation run share by share with
 * a barrier between the shares. The 64-bit tag is opened only in final(),
 * because that buffer is what the caller publishes. final_shares() writes
 * the two shares and does not recombine. A missing generator returns FALSE
 * and does not run the plain compression.
 */

/**
@defgroup mpCommonSipHash SipHash-2-4

@ingroup mpCommon

@brief SipHash-2-4, 16-byte key, 8-byte tag

The caller owns the context. A full block is compressed as soon as it is
full. The last block holds the leftover bytes and the message length in
its top byte, and the length is only the low 8 bits, as in the
specification. v2 is then xored with 0xff and four more rounds run.

@{
*/

static const uint64_t _sip_c[4] = {
	0x736f6d6570736575ULL,
	0x646f72616e646f6dULL,
	0x6c7967656e657261ULL,
	0x7465646279746573ULL,
};

static void _sip_store8(uint8_t *p, uint64_t value) {
	unsigned int i;

	for(i = 0; i < 8u; i++)
		p[i] = (uint8_t)(value >> (8u * i));
}

static void _sip_kill(mp_crypto_siphash_t *ctx) {
	mp_crypto_wipe(ctx, sizeof(*ctx));
	ctx->dead = 1;
}

/* 1 when the two ranges share a byte. Pointers are public. */
static int _sip_overlap(const void *a, size_t an, const void *b, size_t bn) {
	uintptr_t x = (uintptr_t)a;
	uintptr_t y = (uintptr_t)b;

	if(!an || !bn)
		return(0);
	if(x < y)
		return(an > (size_t)(y - x));
	if(y < x)
		return(bn > (size_t)(x - y));
	return(1);
}

#ifndef MP_CRYPTO_SCA

static uint64_t _sip_load8(const uint8_t *p) {
	uint64_t w = 0;
	unsigned int i;

	for(i = 0; i < 8u; i++)
		w |= (uint64_t)p[i] << (8u * i);
	return(w);
}

static void _sip_round(uint64_t v[4]) {
	v[0] += v[1];
	v[1] = (v[1] << 13) | (v[1] >> 51);
	v[1] ^= v[0];
	v[0] = (v[0] << 32) | (v[0] >> 32);
	v[2] += v[3];
	v[3] = (v[3] << 16) | (v[3] >> 48);
	v[3] ^= v[2];
	v[0] += v[3];
	v[3] = (v[3] << 21) | (v[3] >> 43);
	v[3] ^= v[0];
	v[2] += v[1];
	v[1] = (v[1] << 17) | (v[1] >> 47);
	v[1] ^= v[2];
	v[2] = (v[2] << 32) | (v[2] >> 32);
}

/* v3 ^= m; c rounds; v0 ^= m. m is a full little-endian block. */
static void _sip_word(uint64_t v[4], uint64_t m) {
	unsigned int i;

	v[3] ^= m;
	for(i = 0; i < MP_CRYPTO_SIPHASH_CROUND; i++)
		_sip_round(v);
	v[0] ^= m;
}

static mp_ret_t _sip_init_plain(mp_crypto_siphash_t *ctx, const uint8_t *key) {
	uint64_t k0 = _sip_load8(key);
	uint64_t k1 = _sip_load8(key + 8);

	mp_crypto_wipe(ctx, sizeof(*ctx));
	ctx->v[0] = _sip_c[0] ^ k0;
	ctx->v[1] = _sip_c[1] ^ k1;
	ctx->v[2] = _sip_c[2] ^ k0;
	ctx->v[3] = _sip_c[3] ^ k1;
	mp_crypto_wipe(&k0, sizeof(k0));
	mp_crypto_wipe(&k1, sizeof(k1));
	return(TRUE);
}

static mp_ret_t _sip_absorb(mp_crypto_siphash_t *ctx, const uint8_t *data, unsigned int size) {
	while(size > 0) {
		unsigned int room = 8u - ctx->used;
		unsigned int take = size < room ? size : room;
		unsigned int i;

		for(i = 0; i < take; i++)
			ctx->buf[ctx->used + i] = data[i];
		ctx->used = (uint8_t)(ctx->used + take);
		ctx->nbytes = (uint8_t)(ctx->nbytes + take);
		data += take;
		size -= take;
		if(ctx->used == 8u) {
			uint64_t m = _sip_load8(ctx->buf);

			_sip_word(ctx->v, m);
			mp_crypto_wipe(&m, sizeof(m));
			mp_crypto_wipe(ctx->buf, sizeof(ctx->buf));
			ctx->used = 0;
		}
	}
	return(TRUE);
}

static void _sip_finish_plain(mp_crypto_siphash_t *ctx, uint8_t tag[MP_CRYPTO_SIPHASH_SIZE]) {
	uint64_t b = (uint64_t)ctx->nbytes << 56;
	uint64_t t;
	unsigned int i;

	for(i = 0; i < ctx->used; i++)
		b |= (uint64_t)ctx->buf[i] << (8u * i);
	_sip_word(ctx->v, b);
	ctx->v[2] ^= 0xffULL;
	for(i = 0; i < MP_CRYPTO_SIPHASH_DROUND; i++)
		_sip_round(ctx->v);
	t = ctx->v[0] ^ ctx->v[1] ^ ctx->v[2] ^ ctx->v[3];
	_sip_store8(tag, t);
	mp_crypto_wipe(&b, sizeof(b));
	mp_crypto_wipe(&t, sizeof(t));
	_sip_kill(ctx);
}

#else

static void _sip_xor(uint64_t x[2], const uint64_t y[2]) {
	uint64_t a = mp_ct_barrier64(x[0] ^ y[0]);
	uint64_t b = mp_ct_barrier64(x[1] ^ y[1]);

	x[0] = a;
	x[1] = b;
}

/* Public constant onto share 0. Does not recombine the word. */
static void _sip_xor_public(uint64_t x[2], uint64_t y) {
	x[0] = mp_ct_barrier64(x[0] ^ y);
}

/* SipHash rotates left. The barrier split matches keyed BLAKE2b. */
static void _sip_rot(uint64_t x[2], unsigned int n) {
	uint64_t a = mp_ct_barrier64(x[0]);
	uint64_t b = mp_ct_barrier64(x[1]);

	x[0] = mp_ct_barrier64((a << n) | (a >> (64u - n)));
	x[1] = mp_ct_barrier64((b << n) | (b >> (64u - n)));
}

/* Four masked additions. c rounds use 8, d rounds use 16.
 * One pointer per word: a uint64_t v[4][2] parameter decays to a pointer
 * to 16 bytes, and -O2 with the sanitizers then rejects the 64-byte access.
 */
static void _sip_round_m(mp_crypto_mask_rng_t *rng, uint64_t *v0, uint64_t *v1, uint64_t *v2, uint64_t *v3) {
	mp_crypto_mask_add64(rng, v0, v0, v1);
	_sip_rot(v1, 13);
	_sip_xor(v1, v0);
	_sip_rot(v0, 32);
	mp_crypto_mask_add64(rng, v2, v2, v3);
	_sip_rot(v3, 16);
	_sip_xor(v3, v2);
	mp_crypto_mask_add64(rng, v0, v0, v3);
	_sip_rot(v3, 21);
	_sip_xor(v3, v0);
	mp_crypto_mask_add64(rng, v2, v2, v1);
	_sip_rot(v1, 17);
	_sip_xor(v1, v2);
	_sip_rot(v2, 32);
	MP_CRYPTO_MASK_PROBE((uint32_t)v0[0]);
}

static void _sip_put_byte(uint64_t w[2], unsigned int index, uint8_t s0, uint8_t s1) {
	unsigned int sh = index << 3;
	uint64_t mask = (uint64_t)0xff << sh;

	w[0] = mp_ct_barrier64((w[0] & ~mask) | ((uint64_t)s0 << sh));
	w[1] = mp_ct_barrier64((w[1] & ~mask) | ((uint64_t)s1 << sh));
	mp_crypto_wipe(&s0, sizeof(s0));
	mp_crypto_wipe(&s1, sizeof(s1));
}

/* p1 set: that byte is already a share. p1 NULL and secret: mask the raw byte. */
static void _sip_absorb_byte(mp_crypto_mask_rng_t *rng, uint64_t w[2], unsigned int index, uint8_t b0, const uint8_t *p1, int secret) {
	uint8_t s0, s1;

	if(p1) {
		uint32_t s[2];

		s[0] = b0;
		s[1] = *p1;
		mp_crypto_mask_refresh(rng, s);
		s0 = (uint8_t)s[0];
		s1 = (uint8_t)s[1];
		mp_crypto_wipe(s, sizeof(s));
	}
	else if(secret) {
		s1 = (uint8_t)mp_crypto_mask_word(rng);
		s0 = (uint8_t)(b0 ^ s1);
	}
	else {
		s0 = b0;
		s1 = 0;
	}
	_sip_put_byte(w, index, s0, s1);
	mp_crypto_wipe(&s0, sizeof(s0));
	mp_crypto_wipe(&s1, sizeof(s1));
}

/* Eight key bytes into Boolean shares. k1 NULL: k0 is raw and is split one byte at a time. */
static void _sip_share8(mp_crypto_mask_rng_t *rng, uint64_t out[2], const uint8_t *k0, const uint8_t *k1) {
	unsigned int b;

	out[0] = 0;
	out[1] = 0;
	for(b = 0; b < 8u; b++) {
		unsigned int sh = b << 3;
		uint8_t s0, s1;

		if(k1) {
			uint32_t s[2];

			s[0] = k0[b];
			s[1] = k1[b];
			mp_crypto_mask_refresh(rng, s);
			s0 = (uint8_t)s[0];
			s1 = (uint8_t)s[1];
			mp_crypto_wipe(s, sizeof(s));
		}
		else {
			s1 = (uint8_t)mp_crypto_mask_word(rng);
			s0 = (uint8_t)(k0[b] ^ s1);
		}
		out[0] = mp_ct_barrier64(out[0] | ((uint64_t)s0 << sh));
		out[1] = mp_ct_barrier64(out[1] | ((uint64_t)s1 << sh));
		mp_crypto_wipe(&s0, sizeof(s0));
		mp_crypto_wipe(&s1, sizeof(s1));
	}
	mp_crypto_mask_refresh64(rng, out);
	MP_CRYPTO_MASK_PROBE((uint32_t)out[0]);
}

/* One state word: public constant on share 0, then a fresh mask so two words from the same key half do not share a mask. */
static void _sip_install(mp_crypto_mask_rng_t *rng, mp_crypto_siphash_t *ctx, int dst, const uint64_t k[2], uint64_t c) {
	uint64_t t[2];

	t[0] = mp_ct_barrier64(k[0] ^ c);
	t[1] = k[1];
	mp_crypto_mask_refresh64(rng, t);
	ctx->sh_v[dst][0] = t[0];
	ctx->sh_v[dst][1] = t[1];
	MP_CRYPTO_MASK_PROBE((uint32_t)ctx->sh_v[dst][0]);
	mp_crypto_wipe(t, sizeof(t));
}

static void _sip_absorb_word(mp_crypto_mask_rng_t *rng, mp_crypto_siphash_t *ctx, const uint64_t src[2]) {
	uint64_t m[2];
	unsigned int i;

	m[0] = src[0];
	m[1] = src[1];
	mp_crypto_mask_refresh64(rng, m);
	for(i = 0; i < 4u; i++)
		mp_crypto_mask_refresh64(rng, ctx->sh_v[i]);
	_sip_xor(ctx->sh_v[3], m);
	for(i = 0; i < MP_CRYPTO_SIPHASH_CROUND; i++)
		_sip_round_m(rng, ctx->sh_v[0], ctx->sh_v[1], ctx->sh_v[2], ctx->sh_v[3]);
	_sip_xor(ctx->sh_v[0], m);
	MP_CRYPTO_MASK_PROBE((uint32_t)ctx->sh_v[0][0]);
	mp_crypto_wipe(m, sizeof(m));
}

static mp_ret_t _sip_init_masked(mp_crypto_siphash_t *ctx, const uint8_t *key0, const uint8_t *key1) {
	mp_crypto_mask_rng_t rng;
	uint64_t k0[2], k1[2];

	mp_crypto_wipe(ctx, sizeof(*ctx));
	if(mp_crypto_mask_start(&rng) != TRUE) {
		ctx->dead = 1;
		return(FALSE);
	}
	_sip_share8(&rng, k0, key0, key1);
	_sip_share8(&rng, k1, key0 + 8, key1 ? key1 + 8 : NULL);
	_sip_install(&rng, ctx, 0, k0, _sip_c[0]);
	_sip_install(&rng, ctx, 2, k0, _sip_c[2]);
	_sip_install(&rng, ctx, 1, k1, _sip_c[1]);
	_sip_install(&rng, ctx, 3, k1, _sip_c[3]);
	mp_crypto_wipe(k0, sizeof(k0));
	mp_crypto_wipe(k1, sizeof(k1));
	mp_crypto_mask_stop(&rng);
	ctx->masked = 1;
	ctx->dead = 0;
	return(TRUE);
}

static mp_ret_t _sip_absorb_masked(mp_crypto_siphash_t *ctx, const uint8_t *p0, const uint8_t *p1, unsigned int size, int secret) {
	mp_crypto_mask_rng_t rng;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	while(size > 0) {
		_sip_absorb_byte(&rng, ctx->sh_buf, ctx->used, *p0, p1, secret);
		ctx->used++;
		ctx->nbytes++;
		p0++;
		if(p1)
			p1++;
		size--;
		if(ctx->used == 8u) {
			_sip_absorb_word(&rng, ctx, ctx->sh_buf);
			mp_crypto_wipe(ctx->sh_buf, sizeof(ctx->sh_buf));
			ctx->used = 0;
		}
	}
	mp_crypto_mask_stop(&rng);
	return(TRUE);
}

/*
 * out1 NULL publishes the tag into out0 (the only recombination).
 * Otherwise both shares are written and the tag stays shared.
 * Share 0 of the tag is accumulated, then a scrub, then share 1.
 */
static mp_ret_t _sip_final_masked(mp_crypto_siphash_t *ctx, uint8_t *out0, uint8_t *out1) {
	mp_crypto_mask_rng_t rng;
	uint64_t t[2];
	uint8_t b0[8], b1[8];
	unsigned int i;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	ctx->sh_buf[0] = mp_ct_barrier64(ctx->sh_buf[0] | ((uint64_t)ctx->nbytes << 56));
	_sip_absorb_word(&rng, ctx, ctx->sh_buf);
	_sip_xor_public(ctx->sh_v[2], 0xffULL);
	for(i = 0; i < MP_CRYPTO_SIPHASH_DROUND; i++)
		_sip_round_m(&rng, ctx->sh_v[0], ctx->sh_v[1], ctx->sh_v[2], ctx->sh_v[3]);
	for(i = 0; i < 4u; i++)
		mp_crypto_mask_refresh64(&rng, ctx->sh_v[i]);
	t[0] = 0;
	t[1] = 0;
	for(i = 0; i < 4u; i++)
		t[0] = mp_ct_barrier64(t[0] ^ ctx->sh_v[i][0]);
	mp_crypto_mask_scrub(&rng);
	for(i = 0; i < 4u; i++)
		t[1] = mp_ct_barrier64(t[1] ^ ctx->sh_v[i][1]);
	MP_CRYPTO_MASK_PROBE((uint32_t)t[0]);
	_sip_store8(b0, t[0]);
	_sip_store8(b1, t[1]);
	if(out1) {
		for(i = 0; i < MP_CRYPTO_SIPHASH_SIZE; i++) {
			out0[i] = b0[i];
			out1[i] = b1[i];
		}
	}
	else {
		uint64_t w = mp_ct_barrier64(t[0]) ^ mp_ct_barrier64(t[1]);

		_sip_store8(b0, w);
		for(i = 0; i < MP_CRYPTO_SIPHASH_SIZE; i++)
			out0[i] = b0[i];
		mp_crypto_wipe(&w, sizeof(w));
	}
	mp_crypto_wipe(b0, sizeof(b0));
	mp_crypto_wipe(b1, sizeof(b1));
	mp_crypto_wipe(t, sizeof(t));
	_sip_kill(ctx);
	mp_crypto_mask_stop(&rng);
	return(TRUE);
}

#endif

mp_ret_t mp_crypto_siphash_init(mp_crypto_siphash_t *ctx, const void *key, unsigned int keylen) {
	if(!ctx)
		return(FALSE);
	if(keylen != MP_CRYPTO_SIPHASH_KEY || !key) {
		_sip_kill(ctx);
		return(FALSE);
	}
#ifdef MP_CRYPTO_SCA
	return(_sip_init_masked(ctx, (const uint8_t *)key, NULL));
#else
	return(_sip_init_plain(ctx, (const uint8_t *)key));
#endif
}

#ifdef MP_CRYPTO_SCA
mp_ret_t mp_crypto_siphash_init_shares(mp_crypto_siphash_t *ctx, const uint8_t *key0, const uint8_t *key1, unsigned int keylen) {
	if(!ctx)
		return(FALSE);
	if(keylen != MP_CRYPTO_SIPHASH_KEY || !key0 || !key1) {
		_sip_kill(ctx);
		return(FALSE);
	}
	return(_sip_init_masked(ctx, key0, key1));
}
#endif

mp_ret_t mp_crypto_siphash_update(mp_crypto_siphash_t *ctx, const void *data, unsigned int size) {
	if(!ctx || ctx->dead)
		return(FALSE);
	if(size && !data)
		return(FALSE);
	if(!size)
		return(TRUE);
#ifdef MP_CRYPTO_SCA
	if(!ctx->masked) {
		_sip_kill(ctx);
		return(FALSE);
	}
	return(_sip_absorb_masked(ctx, (const uint8_t *)data, NULL, size, 0));
#else
	return(_sip_absorb(ctx, (const uint8_t *)data, size));
#endif
}

#ifdef MP_CRYPTO_SCA
mp_ret_t mp_crypto_siphash_update_shares(mp_crypto_siphash_t *ctx, const uint8_t *in0, const uint8_t *in1, unsigned int size) {
	if(!ctx || ctx->dead)
		return(FALSE);
	if(!ctx->masked || (size > 0 && (!in0 || !in1))) {
		_sip_kill(ctx);
		return(FALSE);
	}
	if(!size)
		return(TRUE);
	return(_sip_absorb_masked(ctx, in0, in1, size, 0));
}

mp_ret_t mp_crypto_siphash_update_secret(mp_crypto_siphash_t *ctx, const void *data, unsigned int size) {
	if(!ctx || ctx->dead)
		return(FALSE);
	if(!ctx->masked || (size > 0 && !data)) {
		_sip_kill(ctx);
		return(FALSE);
	}
	if(!size)
		return(TRUE);
	return(_sip_absorb_masked(ctx, (const uint8_t *)data, NULL, size, 1));
}
#endif

mp_ret_t mp_crypto_siphash_final(mp_crypto_siphash_t *ctx, uint8_t tag[MP_CRYPTO_SIPHASH_SIZE]) {
	if(!ctx || ctx->dead)
		return(FALSE);
	if(!tag || _sip_overlap(tag, MP_CRYPTO_SIPHASH_SIZE, ctx, sizeof(*ctx)))
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	if(!ctx->masked) {
		_sip_kill(ctx);
		return(FALSE);
	}
	return(_sip_final_masked(ctx, tag, NULL));
#else
	_sip_finish_plain(ctx, tag);
	return(TRUE);
#endif
}

#ifdef MP_CRYPTO_SCA
mp_ret_t mp_crypto_siphash_final_shares(mp_crypto_siphash_t *ctx, uint8_t out0[MP_CRYPTO_SIPHASH_SIZE], uint8_t out1[MP_CRYPTO_SIPHASH_SIZE]) {
	if(!ctx || ctx->dead)
		return(FALSE);
	if(!ctx->masked || !out0 || !out1
		|| _sip_overlap(out0, MP_CRYPTO_SIPHASH_SIZE, out1, MP_CRYPTO_SIPHASH_SIZE)
		|| _sip_overlap(out0, MP_CRYPTO_SIPHASH_SIZE, ctx, sizeof(*ctx))
		|| _sip_overlap(out1, MP_CRYPTO_SIPHASH_SIZE, ctx, sizeof(*ctx))) {
		_sip_kill(ctx);
		return(FALSE);
	}
	return(_sip_final_masked(ctx, out0, out1));
}
#endif

void mp_crypto_siphash_free(mp_crypto_siphash_t *ctx) {
	if(!ctx)
		return;
	_sip_kill(ctx);
}

mp_ret_t mp_crypto_siphash(const void *key, unsigned int keylen, const void *data, unsigned int size, uint8_t tag[MP_CRYPTO_SIPHASH_SIZE]) {
	mp_crypto_siphash_t ctx;

	if(!tag)
		return(FALSE);
	if(mp_crypto_siphash_init(&ctx, key, keylen) != TRUE)
		return(FALSE);
	if(mp_crypto_siphash_update(&ctx, data, size) != TRUE) {
		_sip_kill(&ctx);
		return(FALSE);
	}
	if(mp_crypto_siphash_final(&ctx, tag) != TRUE) {
		_sip_kill(&ctx);
		return(FALSE);
	}
	return(TRUE);
}

/**@}*/

#endif
