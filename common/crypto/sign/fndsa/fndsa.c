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

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_FNDSA

#include <crypto/ct.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/shake.h>
#include <crypto/mask.h>
#include <crypto/rng.h>
#include <crypto/fndsa.h>
#include "inner.h"

#ifndef MP_CRYPTO_FNDSA_SLOTS
	#define MP_CRYPTO_FNDSA_SLOTS 1
#endif

#define _FNDSA_N MP_CRYPTO_FNDSA_N
#define _FNDSA_LOGN MP_CRYPTO_FNDSA_LOGN
#define _FNDSA_TMP (72u * _FNDSA_N)

typedef struct {
	union {
		uint8_t b[_FNDSA_TMP];
		uint64_t align;
	} tmp;
	int8_t f[_FNDSA_N];
	int8_t g[_FNDSA_N];
	int8_t F[_FNDSA_N];
	int8_t G[_FNDSA_N];
	int16_t s2[_FNDSA_N];
	uint16_t hm[_FNDSA_N];
	uint8_t sk[MP_CRYPTO_FNDSA_SK_SIZE];
	uint8_t nonce[MP_CRYPTO_FNDSA_NONCE];
	uint8_t seed[48];
	uint8_t body[MP_CRYPTO_FNDSA_SIG_SIZE];
	uint8_t sig[MP_CRYPTO_FNDSA_SIG_SIZE];
#ifdef MP_CRYPTO_SCA
	uint8_t sh0[MP_CRYPTO_FNDSA_SK_SIZE];
	uint8_t sh1[MP_CRYPTO_FNDSA_SK_SIZE];
	uint8_t outk[MP_CRYPTO_FNDSA_PRIV];
#endif
} _fndsa_ws_t;

static _fndsa_ws_t _fndsa_ws[MP_CRYPTO_FNDSA_SLOTS];

MP_CRYPTO_POOL(_fndsa_pool, MP_CRYPTO_FNDSA_SLOTS);

static int _overlap(const void *a, size_t na, const void *b, size_t nb) {
	uintptr_t pa = (uintptr_t)a;
	uintptr_t pb = (uintptr_t)b;

	if(!a || !b || !na || !nb)
		return(0);
	return(pa < pb + nb && pb < pa + na);
}

#ifdef MP_CRYPTO_SCA
static void _put16(uint8_t *p, int16_t v) {
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)((uint16_t)v >> 8);
}

static int16_t _get16(const uint8_t *p) {
	return((int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8)));
}
#endif

/* Encode f, g, F into the Falcon secret-key layout. Returns 1 on success. */
static int _encode_sk(uint8_t *sk, const int8_t *f, const int8_t *g, const int8_t *F) {
	size_t u, v;
	unsigned fg = fndsa_max_fg_bits[_FNDSA_LOGN];
	unsigned FG = fndsa_max_FG_bits[_FNDSA_LOGN];

	sk[0] = (uint8_t)(0x50 + _FNDSA_LOGN);
	u = 1;
	v = fndsa_trim_i8_encode(sk + u, MP_CRYPTO_FNDSA_SK_SIZE - u, f, _FNDSA_LOGN, fg);
	if(!v)
		return(0);
	u += v;
	v = fndsa_trim_i8_encode(sk + u, MP_CRYPTO_FNDSA_SK_SIZE - u, g, _FNDSA_LOGN, fg);
	if(!v)
		return(0);
	u += v;
	v = fndsa_trim_i8_encode(sk + u, MP_CRYPTO_FNDSA_SK_SIZE - u, F, _FNDSA_LOGN, FG);
	if(!v)
		return(0);
	u += v;
	return(u == MP_CRYPTO_FNDSA_SK_SIZE);
}

#ifndef MP_CRYPTO_SCA
static int _decode_sk(const uint8_t *sk, int8_t *f, int8_t *g, int8_t *F) {
	size_t u, v;
	unsigned fg = fndsa_max_fg_bits[_FNDSA_LOGN];
	unsigned FG = fndsa_max_FG_bits[_FNDSA_LOGN];

	if(sk[0] != (uint8_t)(0x50 + _FNDSA_LOGN))
		return(0);
	u = 1;
	v = fndsa_trim_i8_decode(f, _FNDSA_LOGN, fg, sk + u, MP_CRYPTO_FNDSA_SK_SIZE - u);
	if(!v)
		return(0);
	u += v;
	v = fndsa_trim_i8_decode(g, _FNDSA_LOGN, fg, sk + u, MP_CRYPTO_FNDSA_SK_SIZE - u);
	if(!v)
		return(0);
	u += v;
	v = fndsa_trim_i8_decode(F, _FNDSA_LOGN, FG, sk + u, MP_CRYPTO_FNDSA_SK_SIZE - u);
	if(!v)
		return(0);
	u += v;
	return(u == MP_CRYPTO_FNDSA_SK_SIZE);
}
#endif

#ifdef MP_CRYPTO_SCA

/*
 * Masked key: byte 0 is the public header. Then f share 0, f share 1,
 * g share 0, g share 1, F share 0, F share 1. Each share is n int16
 * little-endian values. The two shares of a coefficient add modulo 2^16
 * to the signed coefficient.
 */
static void _sca_store(uint8_t *priv, const int8_t *f, const int8_t *g, const int8_t *F,
		mp_crypto_mask_rng_t *rng) {
	const int8_t *poly[3];
	unsigned int p, u;
	uint8_t *dst;

	poly[0] = f;
	poly[1] = g;
	poly[2] = F;
	priv[0] = (uint8_t)(0x50 + _FNDSA_LOGN);
	dst = priv + 1;
	for(p = 0; p < 3; p++) {
		uint8_t *s0 = dst;
		uint8_t *s1 = dst + 2u * _FNDSA_N;

		for(u = 0; u < _FNDSA_N; u++) {
			int16_t c = (int16_t)poly[p][u];
			int16_t r = (int16_t)mp_crypto_mask_word(rng);

			_put16(s0 + 2u * u, r);
			_put16(s1 + 2u * u, (int16_t)((uint16_t)c - (uint16_t)r));
			MP_CRYPTO_MASK_PROBE((uint32_t)(uint16_t)r);
		}
		dst += 4u * _FNDSA_N;
	}
}

static int _sca_open(const uint8_t *priv, int8_t *f, int8_t *g, int8_t *F) {
	int8_t *poly[3];
	unsigned int p, u;
	const uint8_t *src;

	if(priv[0] != (uint8_t)(0x50 + _FNDSA_LOGN))
		return(0);
	poly[0] = f;
	poly[1] = g;
	poly[2] = F;
	src = priv + 1;
	for(p = 0; p < 3; p++) {
		const uint8_t *s0 = src;
		const uint8_t *s1 = src + 2u * _FNDSA_N;

		for(u = 0; u < _FNDSA_N; u++) {
			uint16_t v = (uint16_t)((uint16_t)_get16(s0 + 2u * u) + (uint16_t)_get16(s1 + 2u * u));

			poly[p][u] = (int8_t)v;
		}
		src += 4u * _FNDSA_N;
	}
	return(1);
}

/* Refresh every arithmetic share. One share of each coefficient is probed. */
static void _sca_refresh(uint8_t *priv, mp_crypto_mask_rng_t *rng) {
	unsigned int p, u;
	uint8_t *dst;

	dst = priv + 1;
	for(p = 0; p < 3; p++) {
		uint8_t *s0 = dst;
		uint8_t *s1 = dst + 2u * _FNDSA_N;

		for(u = 0; u < _FNDSA_N; u++) {
			uint16_t a = (uint16_t)_get16(s0 + 2u * u);
			uint16_t b = (uint16_t)_get16(s1 + 2u * u);
			uint16_t r = (uint16_t)mp_crypto_mask_word(rng);

			a = (uint16_t)(a + r);
			b = (uint16_t)(b - r);
			_put16(s0 + 2u * u, (int16_t)a);
			_put16(s1 + 2u * u, (int16_t)b);
			MP_CRYPTO_MASK_PROBE((uint32_t)a);
		}
		dst += 4u * _FNDSA_N;
	}
}

#ifdef MP_CRYPTO_FNDSA_DETERMINISTIC
/* Split a byte string into Boolean shares and absorb both. */
static void _sca_absorb_secret(mp_crypto_mask_keccak_t *ctx, mp_crypto_mask_rng_t *rng,
		const uint8_t *in, unsigned int len, uint8_t *s0, uint8_t *s1) {
	unsigned int i;

	mp_crypto_mask_fill(rng, s1, len);
	for(i = 0; i < len; i++)
		s0[i] = (uint8_t)(in[i] ^ s1[i]);
	mp_crypto_mask_keccak_absorb(ctx, rng, s0, s1, len);
}

static void _sca_squeeze(mp_crypto_mask_keccak_t *ctx, mp_crypto_mask_rng_t *rng,
		uint8_t *out, unsigned int len, uint8_t *s0, uint8_t *s1) {
	unsigned int i;

	mp_crypto_mask_keccak_squeeze(ctx, rng, s0, s1, len);
	for(i = 0; i < len; i++)
		out[i] = (uint8_t)(s0[i] ^ s1[i]);
}
#endif

#endif /* MP_CRYPTO_SCA */

/*
 * Nonce and sampler seed. Deterministic: SHAKE-256(0x00 || sk || msg).
 * Hedged: 40 + 48 bytes from the RNG. Returns 0 when the draw fails.
 */
static int _coins(_fndsa_ws_t *ws, const uint8_t *sk, const void *msg, unsigned int len, uint8_t attempt
#ifdef MP_CRYPTO_SCA
		, mp_crypto_mask_rng_t *mrng
#endif
		) {
#ifdef MP_CRYPTO_FNDSA_DETERMINISTIC
	static const uint8_t domain = 0x00;
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_keccak_t mk;

	mp_crypto_mask_keccak_init(&mk, 136, 0x1F);
	mp_crypto_mask_keccak_absorb(&mk, mrng, &domain, NULL, 1);
	_sca_absorb_secret(&mk, mrng, sk, MP_CRYPTO_FNDSA_SK_SIZE, ws->sh0, ws->sh1);
	if(len)
		mp_crypto_mask_keccak_absorb(&mk, mrng, msg, NULL, len);
	mp_crypto_mask_keccak_absorb(&mk, mrng, &attempt, NULL, 1);
	_sca_squeeze(&mk, mrng, ws->nonce, MP_CRYPTO_FNDSA_NONCE, ws->sh0, ws->sh1);
	_sca_squeeze(&mk, mrng, ws->seed, 48, ws->sh0, ws->sh1);
	mp_crypto_mask_keccak_wipe(&mk);
#else
	mp_crypto_shake256_t sc;

	mp_crypto_shake256_init(&sc);
	mp_crypto_shake256_absorb(&sc, &domain, 1);
	mp_crypto_shake256_absorb(&sc, sk, MP_CRYPTO_FNDSA_SK_SIZE);
	if(len)
		mp_crypto_shake256_absorb(&sc, msg, len);
	mp_crypto_shake256_absorb(&sc, &attempt, 1);
	mp_crypto_shake256_finalize(&sc);
	mp_crypto_shake256_squeeze(&sc, ws->nonce, MP_CRYPTO_FNDSA_NONCE);
	mp_crypto_shake256_squeeze(&sc, ws->seed, 48);
	mp_crypto_wipe(&sc, sizeof(sc));
#endif
	return(1);
#else
#ifdef SUPPORT_COMMON_CRYPTO_RNG
	(void)sk;
	(void)msg;
	(void)len;
#ifdef MP_CRYPTO_SCA
	(void)mrng;
#endif
	(void)attempt;
	if(mp_crypto_rng_bytes(ws->nonce, MP_CRYPTO_FNDSA_NONCE) != TRUE)
		return(0);
	if(mp_crypto_rng_bytes(ws->seed, 48) != TRUE)
		return(0);
	return(1);
#else
	(void)ws;
	(void)sk;
	(void)msg;
	(void)len;
	(void)attempt;
#ifdef MP_CRYPTO_SCA
	(void)mrng;
#endif
	return(0);
#endif
#endif
}

/* One signing attempt. Returns the compressed body length, or 0. */
static size_t _sign_once(_fndsa_ws_t *ws, const void *msg, unsigned int len
#ifdef MP_CRYPTO_SCA
		, mp_crypto_mask_rng_t *mrng
#endif
		) {
	inner_shake256_context sc;
	size_t body = MP_CRYPTO_FNDSA_SIG_SIZE - 1u - MP_CRYPTO_FNDSA_NONCE;
	size_t v;

	inner_shake256_init(&sc);
	inner_shake256_inject(&sc, ws->nonce, MP_CRYPTO_FNDSA_NONCE);
	if(len)
		inner_shake256_inject(&sc, msg, len);
	inner_shake256_flip(&sc);
	fndsa_hash_to_point_ct(&sc, ws->hm, _FNDSA_LOGN, ws->tmp.b);
	inner_shake256_ctx_release(&sc);

	{
		fndsa_xof_t xof;

#ifdef MP_CRYPTO_SCA
		fndsa_xof_init_masked(&xof, mrng, ws->seed, 48);
#else
		fndsa_xof_init_plain(&xof, ws->seed, 48);
#endif
		fndsa_sign_dyn(ws->s2, &xof, ws->f, ws->g, ws->F, ws->G, ws->hm, _FNDSA_LOGN, ws->tmp.b);
		fndsa_xof_wipe(&xof);
	}

	v = fndsa_comp_encode(ws->body, body, ws->s2, _FNDSA_LOGN);
	return(v);
}

static unsigned int _sign_locked(_fndsa_ws_t *ws, const void *priv, const void *msg, unsigned int len,
		uint8_t *sig
#ifdef MP_CRYPTO_SCA
		, uint8_t *priv_out
#endif
		) {
	unsigned int attempt;
	size_t v;
	unsigned int i;
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t mrng;
#endif

#ifdef MP_CRYPTO_SCA
	if(mp_crypto_mask_start(&mrng) != TRUE)
		return(0);
	if(!_sca_open(priv, ws->f, ws->g, ws->F)) {
		mp_crypto_mask_stop(&mrng);
		return(0);
	}
	memcpy(ws->outk, priv, MP_CRYPTO_FNDSA_PRIV);
	_sca_refresh(ws->outk, &mrng);
#else
	if(!_decode_sk(priv, ws->f, ws->g, ws->F))
		return(0);
	if(!_encode_sk(ws->sk, ws->f, ws->g, ws->F))
		return(0);
#endif
	if(!fndsa_complete_private(ws->G, ws->f, ws->g, ws->F, _FNDSA_LOGN, ws->tmp.b)) {
#ifdef MP_CRYPTO_SCA
		mp_crypto_mask_stop(&mrng);
#endif
		return(0);
	}

#ifdef MP_CRYPTO_SCA
	if(!_encode_sk(ws->sk, ws->f, ws->g, ws->F)) {
		mp_crypto_mask_stop(&mrng);
		return(0);
	}
#endif
	for(attempt = 0; attempt < 32; attempt++) {
#ifdef MP_CRYPTO_SCA
		if(!_coins(ws, ws->sk, msg, len, (uint8_t)attempt, &mrng)) {
#else
		if(!_coins(ws, ws->sk, msg, len, (uint8_t)attempt)) {
#endif
#ifdef MP_CRYPTO_SCA
			mp_crypto_mask_stop(&mrng);
#endif
			return(0);
		}
#ifdef MP_CRYPTO_SCA
		v = _sign_once(ws, msg, len, &mrng);
#else
		v = _sign_once(ws, msg, len);
#endif
		/* The compressed length depends on s2. The fit bit is the public
		 * accept of this attempt, the same rule as ML-DSA rejection. */
		if(mp_ct_public(v != 0)) {
			unsigned int body = MP_CRYPTO_FNDSA_SIG_SIZE - 1u - MP_CRYPTO_FNDSA_NONCE;

			ws->sig[0] = (uint8_t)(0x30 + _FNDSA_LOGN);
			memcpy(ws->sig + 1, ws->nonce, MP_CRYPTO_FNDSA_NONCE);
			for(i = 0; i < body; i++) {
				uint32_t take = mp_ct_mask(mp_ct_lt(i, (uint32_t)v));

				ws->sig[1u + MP_CRYPTO_FNDSA_NONCE + i] = (uint8_t)mp_ct_select(take, ws->body[i], 0);
			}
			memcpy(sig, ws->sig, MP_CRYPTO_FNDSA_SIG_SIZE);
#ifdef MP_CRYPTO_SCA
			memcpy(priv_out, ws->outk, MP_CRYPTO_FNDSA_PRIV);
			mp_crypto_mask_stop(&mrng);
#endif
			return(MP_CRYPTO_FNDSA_SIG_SIZE);
		}
	}
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_stop(&mrng);
#endif
	return(0);
}

mp_ret_t mp_crypto_fndsa_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	_fndsa_ws_t *ws;
	fndsa_xof_t rng;
	uint16_t h[_FNDSA_N];
	size_t v;
	mp_ret_t ret = FALSE;
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t mrng;
	int started = 0;
#endif

	if(!seed || !priv || !pub || seedlen != MP_CRYPTO_FNDSA_SEED)
		return(FALSE);
	key = mp_crypto_pool_take(&_fndsa_pool, &slot);
	bn = mp_crypto_bn_enter();
	ws = &_fndsa_ws[slot];
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_mask_start(&mrng) != TRUE)
		goto out;
	started = 1;
#endif
#ifdef MP_CRYPTO_SCA
	fndsa_xof_init_masked(&rng, &mrng, seed, MP_CRYPTO_FNDSA_SEED);
#else
	fndsa_xof_init_plain(&rng, seed, MP_CRYPTO_FNDSA_SEED);
#endif
	fndsa_keygen(&rng, ws->f, ws->g, ws->F, NULL, h, _FNDSA_LOGN, ws->tmp.b);
	fndsa_xof_wipe(&rng);
	if(!_encode_sk(ws->sk, ws->f, ws->g, ws->F))
		goto out;
	((uint8_t *)pub)[0] = (uint8_t)(0x00 + _FNDSA_LOGN);
	v = fndsa_modq_encode((uint8_t *)pub + 1, MP_CRYPTO_FNDSA_PK_SIZE - 1, h, _FNDSA_LOGN);
	if(v != MP_CRYPTO_FNDSA_PK_SIZE - 1)
		goto out;
#ifdef MP_CRYPTO_SCA
	_sca_store(priv, ws->f, ws->g, ws->F, &mrng);
#else
	memcpy(priv, ws->sk, MP_CRYPTO_FNDSA_SK_SIZE);
#endif
	ret = TRUE;
out:
#ifdef MP_CRYPTO_SCA
	if(started)
		mp_crypto_mask_stop(&mrng);
#endif
	mp_crypto_wipe(h, sizeof(h));
	mp_crypto_wipe(ws, sizeof(*ws));
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_fndsa_pool, slot, key);
	return(ret);
}

static unsigned int _sign_entry(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig, int copy_key) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	_fndsa_ws_t *ws;
	unsigned int ret = 0;

	if(!priv || !sig || (len && !msg))
		return(0);
	if(copy_key && (!priv_out || _overlap(priv, MP_CRYPTO_FNDSA_PRIV, priv_out, MP_CRYPTO_FNDSA_PRIV)
			|| _overlap(sig, MP_CRYPTO_FNDSA_SIG_SIZE, priv, MP_CRYPTO_FNDSA_PRIV)
			|| _overlap(sig, MP_CRYPTO_FNDSA_SIG_SIZE, priv_out, MP_CRYPTO_FNDSA_PRIV)))
		return(0);
	key = mp_crypto_pool_take(&_fndsa_pool, &slot);
	bn = mp_crypto_bn_enter();
	ws = &_fndsa_ws[slot];
#ifdef MP_CRYPTO_SCA
	ret = _sign_locked(ws, priv, msg, len, sig, copy_key ? priv_out : (uint8_t *)priv);
#else
	ret = _sign_locked(ws, priv, msg, len, sig);
	if(ret && copy_key)
		memcpy(priv_out, priv, MP_CRYPTO_FNDSA_PRIV);
#endif
	mp_crypto_wipe(ws, sizeof(*ws));
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_fndsa_pool, slot, key);
	return(ret);
}

unsigned int mp_crypto_fndsa_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig) {
	return(_sign_entry(priv, NULL, msg, len, sig, 0));
}

unsigned int mp_crypto_fndsa_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	return(_sign_entry(priv, priv_out, msg, len, sig, 1));
}

mp_bool_t mp_crypto_fndsa_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	_fndsa_ws_t *ws;
	const uint8_t *s = sig;
	uint16_t h[_FNDSA_N];
	size_t body, v;
	mp_bool_t ret = NO;

	if(!pub || !sig || (len && !msg) || siglen != MP_CRYPTO_FNDSA_SIG_SIZE)
		return(NO);
	if(s[0] != (uint8_t)(0x30 + _FNDSA_LOGN))
		return(NO);
	if(((const uint8_t *)pub)[0] != (uint8_t)(0x00 + _FNDSA_LOGN))
		return(NO);
	key = mp_crypto_pool_take(&_fndsa_pool, &slot);
	bn = mp_crypto_bn_enter();
	ws = &_fndsa_ws[slot];
	if(fndsa_modq_decode(h, _FNDSA_LOGN, (const uint8_t *)pub + 1, MP_CRYPTO_FNDSA_PK_SIZE - 1)
			!= MP_CRYPTO_FNDSA_PK_SIZE - 1)
		goto out;
	fndsa_to_ntt_monty(h, _FNDSA_LOGN);
	body = MP_CRYPTO_FNDSA_SIG_SIZE - 1u - MP_CRYPTO_FNDSA_NONCE;
	v = fndsa_comp_decode(ws->s2, _FNDSA_LOGN, s + 1 + MP_CRYPTO_FNDSA_NONCE, body);
	if(!v)
		goto out;
	if(v != body) {
		while(v < body) {
			if(s[1 + MP_CRYPTO_FNDSA_NONCE + v] != 0)
				goto out;
			v++;
		}
	}
	{
		inner_shake256_context sc;

		inner_shake256_init(&sc);
		inner_shake256_inject(&sc, s + 1, MP_CRYPTO_FNDSA_NONCE);
		if(len)
			inner_shake256_inject(&sc, msg, len);
		inner_shake256_flip(&sc);
		fndsa_hash_to_point_ct(&sc, ws->hm, _FNDSA_LOGN, ws->tmp.b);
		inner_shake256_ctx_release(&sc);
	}
	if(fndsa_verify_raw(ws->hm, ws->s2, h, _FNDSA_LOGN, ws->tmp.b))
		ret = YES;
out:
	mp_crypto_wipe(h, sizeof(h));
	mp_crypto_wipe(ws, sizeof(*ws));
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_fndsa_pool, slot, key);
	return(ret);
}

#endif
