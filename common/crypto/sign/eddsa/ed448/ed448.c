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

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_EDDSA_ED448

#include <crypto/mask.h>
#include <crypto/shake.h>
#include <crypto/edwards448.h>

/**
@defgroup mpCommonEd448 Ed448

@ingroup mpCommon

@brief Ed448 signatures (RFC 8032 pure EdDSA, phflag 0)

dom4(0, context) is "SigEd448" || 0x00 || octet(context length) || context.
Empty context is those 10 bytes. A context longer than 255 bytes is rejected.
H(x) = SHAKE256(dom4 || x, 114). The seed hash is SHAKE256(seed, 114) with
no domain. The prune clears the two low bits of the first octet, clears the
last octet, and sets the top bit of the second-to-last octet.

Without MP_CRYPTO_SCA the private key is the seed and the signature is the
RFC 8032 digest. With MP_CRYPTO_SCA the stored key is a0 || a1 || prefix0 ||
prefix1 || A. The seed hash and the nonce use the masked sponge (rate 136,
pad 0x1F). The nonce mixes a fresh Z ahead of the prefix shares, in its own
rate block, after dom4. The 912-bit digest is reduced from shares with a full
division, and r is not recombined. No entropy fails the call and writes nothing.
Verification multiplies both sides of the group equation by the cofactor 4.

@{
*/

#define _RATE 136
#define _PAD 0x1f

#ifdef MP_CRYPTO_SCA
#define _OFF_A0 0u
#define _OFF_A1 57u
#define _OFF_P0 114u
#define _OFF_P1 171u
#define _OFF_PK 228u
#endif

static int _dom4(uint8_t dom[265], unsigned int *domlen, const void *ctx, unsigned int ctxlen) {
	if(ctxlen > 255 || (ctxlen && !ctx))
		return(0);
	memcpy(dom, "SigEd448", 8);
	dom[8] = 0;
	dom[9] = (uint8_t)ctxlen;
	if(ctxlen)
		memcpy(dom + 10, ctx, ctxlen);
	*domlen = 10u + ctxlen;
	return(1);
}

static void _shake114(uint8_t out[114], const uint8_t *dom, unsigned int domlen, const uint8_t *a, unsigned int an, const uint8_t *b, unsigned int bn, const uint8_t *c, unsigned int cn) {
	mp_crypto_shake256_t sh;

	mp_crypto_shake256_init(&sh);
	mp_crypto_shake256_absorb(&sh, dom, domlen);
	if(an)
		mp_crypto_shake256_absorb(&sh, a, an);
	if(bn)
		mp_crypto_shake256_absorb(&sh, b, bn);
	if(cn)
		mp_crypto_shake256_absorb(&sh, c, cn);
	mp_crypto_shake256_finalize(&sh);
	mp_crypto_shake256_squeeze(&sh, out, 114);
	mp_crypto_wipe(&sh, sizeof(sh));
}

#ifndef MP_CRYPTO_SCA
static void _public_from(mp_crypto_ed448_ws *ws, const uint8_t priv[57], uint8_t pub[57], uint8_t prefix[57]) {
	uint8_t h[114];
	uint8_t s[57];

	mp_crypto_ed448_ready(ws);
	mp_crypto_shake256(h, 114, priv, 57);
	memcpy(s, h, 57);
	if(prefix)
		memcpy(prefix, h + 57, 57);
	mp_crypto_ed448_prune(s);
	mp_crypto_ed448_scalarmult(ws, &ws->acc, s, &ws->base);
	mp_crypto_ed448_encode(ws, pub, &ws->acc);
	mp_crypto_wipe(h, sizeof(h));
	mp_crypto_wipe(s, sizeof(s));
}
#endif

static mp_bool_t _verify_locked(mp_crypto_ed448_ws *ws, const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen, const void *ctx, unsigned int ctxlen);
static void _public_locked(mp_crypto_ed448_ws *ws, const void *priv, void *pub);
static mp_ret_t _import_locked(mp_crypto_ed448_ws *ws, const void *seed57, void *priv);

#ifndef MP_CRYPTO_SCA
static mp_ret_t _import_locked(mp_crypto_ed448_ws *ws, const void *seed57, void *priv) {
	(void)ws;
	if(!seed57 || !priv)
		return(FALSE);
	memcpy(priv, seed57, MP_CRYPTO_ED448_SEED);
	return(TRUE);
}
#endif

static mp_ret_t _keypair_locked(mp_crypto_ed448_ws *ws, const void *seed, unsigned int seedlen, void *priv, void *pub) {
	if(!seed || !priv || !pub || seedlen < MP_CRYPTO_ED448_SEED)
		return(FALSE);
	if(_import_locked(ws, seed, priv) != TRUE)
		return(FALSE);
	_public_locked(ws, priv, pub);
	return(TRUE);
}

/**
 * @brief Private key and its public key
 * @param[in] seed MP_CRYPTO_ED448_SEED bytes
 * @param[in] seedlen At least that
 * @param[out] priv MP_CRYPTO_ED448_PRIV bytes
 * @param[out] pub 57 bytes
 * @return FALSE when the seed is shorter, or when MP_CRYPTO_SCA has no mask entropy
 */
mp_ret_t mp_crypto_ed448_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub) {
	mp_crypto_lock_t key;
	mp_crypto_ed448_ws *ws;
	mp_ret_t ret;

	key = mp_crypto_ed448_ws_take(&ws);
	ret = _keypair_locked(ws, seed, seedlen, priv, pub);
	mp_crypto_ed448_wipe(ws);
	mp_crypto_ed448_ws_give(ws, key);
	return(ret);
}

static void _public_locked(mp_crypto_ed448_ws *ws, const void *priv, void *pub) {
#ifdef MP_CRYPTO_SCA
	(void)ws;
	memcpy(pub, (const uint8_t *)priv + _OFF_PK, MP_CRYPTO_ED448_PUB);
	mp_ct_public_mem(pub, MP_CRYPTO_ED448_PUB);
#else
	_public_from(ws, priv, pub, NULL);
#endif
}

/**
 * @brief Public key of a private key
 * @param[in] priv MP_CRYPTO_ED448_PRIV bytes
 * @param[out] pub 57 bytes
 */
void mp_crypto_ed448_public(const void *priv, void *pub) {
	mp_crypto_lock_t key;
	mp_crypto_ed448_ws *ws;

	key = mp_crypto_ed448_ws_take(&ws);
	_public_locked(ws, priv, pub);
	mp_crypto_ed448_wipe(ws);
	mp_crypto_ed448_ws_give(ws, key);
}

#ifdef MP_CRYPTO_SCA
static void b_refresh(mp_crypto_mask_rng_t *rng, uint8_t *a, uint8_t *b, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++) {
		uint32_t s[2];

		s[0] = a[i];
		s[1] = b[i];
		mp_crypto_mask_refresh(rng, s);
		a[i] = (uint8_t)s[0];
		b[i] = (uint8_t)s[1];
	}
}

static void b_split(mp_crypto_mask_rng_t *rng, uint8_t *a, uint8_t *b, const uint8_t *src, unsigned int n) {
	unsigned int i;

	mp_crypto_mask_fill(rng, b, n);
	for(i = 0; i < n; i++)
		a[i] = (uint8_t)(src[i] ^ b[i]);
	b_refresh(rng, a, b, n);
}

static void _sca_refresh_a(mp_crypto_mask_rng_t *rng, uint8_t a0[57], uint8_t a1[57]) {
	uint8_t wide[114], r[57];

	mp_crypto_mask_fill(rng, wide, 114);
	mp_crypto_ed448_reduce(r, wide, 114);
	mp_crypto_ed448_add_mod(a0, a0, r);
	mp_crypto_mask_scrub(rng);
	mp_crypto_ed448_sub_mod(a1, a1, r);
	mp_crypto_wipe(wide, sizeof(wide));
	mp_crypto_wipe(r, sizeof(r));
}

static void _sca_refresh_p(mp_crypto_mask_rng_t *rng, uint8_t p0[57], uint8_t p1[57]) {
	uint8_t m[57];
	unsigned int i;

	mp_crypto_mask_fill(rng, m, 57);
	for(i = 0; i < 57; i++)
		p0[i] = (uint8_t)(p0[i] ^ m[i]);
	mp_crypto_mask_scrub(rng);
	for(i = 0; i < 57; i++)
		p1[i] = (uint8_t)(p1[i] ^ m[i]);
	mp_crypto_wipe(m, sizeof(m));
}

static void _sca_load(mp_crypto_mask_rng_t *rng, const uint8_t *sk, uint8_t a0[57], uint8_t a1[57], uint8_t p0[57], uint8_t p1[57], uint8_t pub[57]) {
	memcpy(a0, sk + _OFF_A0, 57);
	memcpy(p0, sk + _OFF_P0, 57);
	memcpy(pub, sk + _OFF_PK, MP_CRYPTO_ED448_PUB);
	mp_ct_public_mem(pub, MP_CRYPTO_ED448_PUB);
	mp_crypto_mask_scrub(rng);
	memcpy(a1, sk + _OFF_A1, 57);
	memcpy(p1, sk + _OFF_P1, 57);
}

static void _sca_commit(mp_crypto_mask_rng_t *rng, uint8_t *sk, const uint8_t a0[57], const uint8_t a1[57], const uint8_t p0[57], const uint8_t p1[57]) {
	memcpy(sk + _OFF_A0, a0, 57);
	memcpy(sk + _OFF_P0, p0, 57);
	mp_crypto_mask_scrub(rng);
	memcpy(sk + _OFF_A1, a1, 57);
	memcpy(sk + _OFF_P1, p1, 57);
}

static void _sca_store(mp_crypto_mask_rng_t *rng, uint8_t *sk, const uint8_t a0[57], const uint8_t a1[57], const uint8_t p0[57], const uint8_t p1[57], const uint8_t pub[57]) {
	_sca_commit(rng, sk, a0, a1, p0, p1);
	memcpy(sk + _OFF_PK, pub, MP_CRYPTO_ED448_PUB);
	mp_ct_public_mem(sk + _OFF_PK, MP_CRYPTO_ED448_PUB);
}

/** Clear the public prune bits on both shares, then set bit 447 on one. */
static void _prune_shares(uint8_t h0[57], uint8_t h1[57]) {
	h0[0] &= 0xfc;
	h1[0] &= 0xfc;
	h0[55] &= 0x7f;
	h1[55] &= 0x7f;
	h0[56] = 0;
	h1[56] = 0;
	h0[55] = (uint8_t)(h0[55] ^ 0x80);
}

static mp_ret_t _import_locked(mp_crypto_ed448_ws *ws, const void *seed57, void *priv) {
	mp_crypto_mask_rng_t rng;
	mp_crypto_mask_keccak_t kec;
	uint8_t b0[57], b1[57], h0[114], h1[114];
	uint8_t a0[57], a1[57], pub[57];
	mp_ret_t ok = FALSE;

	if(!seed57 || !priv)
		return(FALSE);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	mp_crypto_ed448_ready(ws);
	b_split(&rng, b0, b1, seed57, MP_CRYPTO_ED448_SEED);
	mp_crypto_mask_keccak_init(&kec, _RATE, _PAD);
	mp_crypto_mask_keccak_absorb(&kec, &rng, b0, b1, MP_CRYPTO_ED448_SEED);
	mp_crypto_mask_keccak_squeeze(&kec, &rng, h0, h1, 114);
	mp_crypto_mask_keccak_wipe(&kec);
	_prune_shares(h0, h1);
	if(mp_crypto_ed448_shares_mod(&rng, a0, a1, h0, h1, 57, 448) == TRUE) {
		mp_crypto_wipe(h0, 57);
		mp_crypto_wipe(h1, 57);
		_sca_refresh_p(&rng, h0 + 57, h1 + 57);
		mp_crypto_ed448_sum_base(ws, &ws->acc, &rng, a0, a1);
		mp_crypto_ed448_encode(ws, pub, &ws->acc);
		mp_ct_public_mem(pub, MP_CRYPTO_ED448_PUB);
		_sca_store(&rng, priv, a0, a1, h0 + 57, h1 + 57, pub);
		ok = TRUE;
	}
	mp_crypto_wipe(b0, sizeof(b0));
	mp_crypto_wipe(b1, sizeof(b1));
	mp_crypto_wipe(h0, sizeof(h0));
	mp_crypto_wipe(h1, sizeof(h1));
	mp_crypto_wipe(a0, sizeof(a0));
	mp_crypto_wipe(a1, sizeof(a1));
	mp_crypto_wipe(pub, sizeof(pub));
	mp_crypto_wipe(&kec, sizeof(kec));
	mp_crypto_mask_stop(&rng);
	return(ok);
}
#endif

/**
 * @brief Seed to the stored private key
 * @param[in] seed57 MP_CRYPTO_ED448_SEED bytes
 * @param[out] priv MP_CRYPTO_ED448_PRIV bytes
 * @return FALSE when a pointer is missing or MP_CRYPTO_SCA has no mask entropy
 */
mp_ret_t mp_crypto_ed448_priv_import(const void *seed57, void *priv) {
	mp_crypto_lock_t key;
	mp_crypto_ed448_ws *ws;
	mp_ret_t ret;

	key = mp_crypto_ed448_ws_take(&ws);
	ret = _import_locked(ws, seed57, priv);
	mp_crypto_ed448_wipe(ws);
	mp_crypto_ed448_ws_give(ws, key);
	return(ret);
}

static int _overlap(const void *a, const void *b, unsigned int n) {
	const uint8_t *x = a;
	const uint8_t *y = b;

	if(!x || !y)
		return(1);
	return(x < y + n && y < x + n);
}

#ifdef MP_CRYPTO_SCA
/** Masked SHAKE256(dom4 || Z || prefix || M). Z and the prefix fill one rate. */
static int _nonce(mp_crypto_mask_rng_t *rng, uint8_t r0[57], uint8_t r1[57], const uint8_t *dom, unsigned int domlen, const uint8_t p0[57], const uint8_t p1[57], const void *msg, unsigned int len) {
	mp_crypto_mask_keccak_t kec;
	uint8_t b0[_RATE], b1[_RATE], h0[114], h1[114], gap[_RATE];
	unsigned int filled;
	int ok = 0;

	mp_crypto_mask_keccak_init(&kec, _RATE, _PAD);
	mp_crypto_mask_keccak_absorb(&kec, rng, dom, NULL, domlen);
	/* Public length. A remainder would compile to a long multiply. */
	filled = domlen;
	while(filled >= _RATE)
		filled -= _RATE;
	if(filled) {
		memset(gap, 0, _RATE - filled);
		mp_crypto_mask_keccak_absorb(&kec, rng, gap, NULL, _RATE - filled);
	}
	mp_crypto_mask_fill(rng, b0, 57);
	mp_crypto_mask_fill(rng, b1, 57);
	memcpy(b0 + 57, p0, 57);
	memcpy(b1 + 57, p1, 57);
	mp_crypto_mask_fill(rng, b0 + 114, _RATE - 114);
	memcpy(b1 + 114, b0 + 114, _RATE - 114);
	b_refresh(rng, b0, b1, _RATE);
	mp_crypto_mask_keccak_absorb(&kec, rng, b0, b1, _RATE);
	if(len)
		mp_crypto_mask_keccak_absorb(&kec, rng, (const uint8_t *)msg, NULL, len);
	mp_crypto_mask_keccak_squeeze(&kec, rng, h0, h1, 114);
	if(mp_crypto_ed448_shares_digest(rng, r0, r1, h0, h1) == TRUE)
		ok = 1;
	mp_crypto_mask_keccak_wipe(&kec);
	mp_crypto_wipe(b0, sizeof(b0));
	mp_crypto_wipe(b1, sizeof(b1));
	mp_crypto_wipe(h0, sizeof(h0));
	mp_crypto_wipe(h1, sizeof(h1));
	mp_crypto_wipe(gap, sizeof(gap));
	mp_crypto_wipe(&kec, sizeof(kec));
	return(ok);
}
#endif

static unsigned int _sign_locked(mp_crypto_ed448_ws *ws, const void *priv, void *priv_out, const void *msg, unsigned int len, const void *ctx, unsigned int ctxlen, uint8_t *sig) {
	uint8_t pub[57], h[114], k[57], dom[265];
	unsigned int domlen = 0;
#ifndef MP_CRYPTO_SCA
	uint8_t prefix[57], s[57], r[57];
#endif
	unsigned int ret = 0;
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t rng;
	int rng_on = 0;
	int have = 0;
	uint8_t a0[57], a1[57], p0[57], p1[57], f0[57], f1[57], r0[57], r1[57];
#endif

	if(!priv || !priv_out || !sig || (len && !msg))
		return(0);
	if(!_dom4(dom, &domlen, ctx, ctxlen))
		return(0);
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(0);
	rng_on = 1;
	mp_crypto_ed448_ready(ws);
	_sca_load(&rng, priv, a0, a1, f0, f1, pub);
	_sca_refresh_a(&rng, a0, a1);
	_sca_refresh_p(&rng, f0, f1);
	if(_nonce(&rng, r0, r1, dom, domlen, f0, f1, msg, len))
		have = 1;
	if(have) {
		uint32_t w;

		mp_crypto_ed448_sum_base(ws, &ws->acc, &rng, r0, r1);
		mp_crypto_ed448_encode(ws, sig, &ws->acc);
		mp_ct_public_mem(sig, 57);
		_shake114(h, dom, domlen, sig, 57, pub, 57, len ? msg : NULL, len);
		mp_crypto_ed448_reduce(k, h, 114);
		mp_crypto_ed448_mul_shares(&rng, p0, p1, k, a0, a1);
		w = (uint32_t)p0[0] | ((uint32_t)p0[1] << 8) | ((uint32_t)p0[2] << 16) | ((uint32_t)p0[3] << 24);
		MP_CRYPTO_MASK_PROBE(w);
		(void)w;
		mp_crypto_ed448_add_mod(r0, r0, p0);
		mp_crypto_ed448_add_mod(r0, r0, r1);
		mp_crypto_ed448_add_mod(sig + 57, r0, p1);
		mp_ct_public_mem(sig + 57, 57);
		ret = MP_CRYPTO_ED448_SIG;
	}
#else
	_public_from(ws, priv, pub, prefix);
	mp_crypto_shake256(h, 114, priv, 57);
	memcpy(s, h, 57);
	mp_crypto_ed448_prune(s);
	_shake114(h, dom, domlen, prefix, 57, len ? msg : NULL, len, NULL, 0);
	mp_crypto_ed448_reduce(r, h, 114);
	mp_crypto_ed448_scalarmult(ws, &ws->acc, r, &ws->base);
	mp_crypto_ed448_encode(ws, sig, &ws->acc);
	_shake114(h, dom, domlen, sig, 57, pub, 57, len ? msg : NULL, len);
	mp_crypto_ed448_reduce(k, h, 114);
	mp_crypto_ed448_muladd(sig + 57, k, s, r);
	ret = MP_CRYPTO_ED448_SIG;
#endif
#ifdef MP_CRYPTO_ED448_VERIFY_SIGNED
	if(ret == MP_CRYPTO_ED448_SIG && _verify_locked(ws, pub, msg, len, sig, MP_CRYPTO_ED448_SIG, ctx, ctxlen) != YES) {
		mp_crypto_wipe(sig, MP_CRYPTO_ED448_SIG);
		ret = 0;
	}
#endif
#ifdef MP_CRYPTO_SCA
	if(ret == MP_CRYPTO_ED448_SIG)
		_sca_store(&rng, priv_out, a0, a1, f0, f1, pub);
#else
	if(ret == MP_CRYPTO_ED448_SIG && priv_out != priv)
		memcpy(priv_out, priv, MP_CRYPTO_ED448_PRIV);
#endif
	mp_crypto_wipe(h, sizeof(h));
	mp_crypto_wipe(k, sizeof(k));
	mp_crypto_wipe(dom, sizeof(dom));
	mp_crypto_wipe(pub, sizeof(pub));
#ifndef MP_CRYPTO_SCA
	mp_crypto_wipe(prefix, sizeof(prefix));
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(r, sizeof(r));
#else
	mp_crypto_wipe(a0, sizeof(a0));
	mp_crypto_wipe(a1, sizeof(a1));
	mp_crypto_wipe(p0, sizeof(p0));
	mp_crypto_wipe(p1, sizeof(p1));
	mp_crypto_wipe(f0, sizeof(f0));
	mp_crypto_wipe(f1, sizeof(f1));
	mp_crypto_wipe(r0, sizeof(r0));
	mp_crypto_wipe(r1, sizeof(r1));
	if(rng_on)
		mp_crypto_mask_stop(&rng);
#endif
	return(ret);
}

/**
 * @brief Sign with an explicit context
 * @param[in,out] priv MP_CRYPTO_ED448_PRIV bytes
 * @param[in] msg Message, may be empty
 * @param[in] len Bytes of msg
 * @param[in] ctx Context, ignored when ctxlen is 0
 * @param[in] ctxlen At most 255
 * @param[out] sig 114 bytes
 * @return 114, or 0
 */
unsigned int mp_crypto_ed448_sign_ctx(const void *priv, const void *msg, unsigned int len, const void *ctx, unsigned int ctxlen, uint8_t *sig) {
	mp_crypto_lock_t key;
	mp_crypto_ed448_ws *ws;
	unsigned int ret;

	key = mp_crypto_ed448_ws_take(&ws);
	ret = _sign_locked(ws, priv, (void *)priv, msg, len, ctx, ctxlen, sig);
	mp_crypto_ed448_wipe(ws);
	mp_crypto_ed448_ws_give(ws, key);
	return(ret);
}

/**
 * @brief Sign, empty context
 * @param[in,out] priv MP_CRYPTO_ED448_PRIV bytes
 * @param[in] msg Message, may be empty
 * @param[in] len Bytes of msg
 * @param[out] sig 114 bytes
 * @return 114, or 0
 */
unsigned int mp_crypto_ed448_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig) {
	return(mp_crypto_ed448_sign_ctx(priv, msg, len, NULL, 0, sig));
}

/**
 * @brief Sign into a second key buffer
 * @param[in] priv Not written
 * @param[out] priv_out Refreshed key, or a copy of the seed without MP_CRYPTO_SCA
 * @param[in] msg Message
 * @param[in] len Bytes of msg
 * @param[out] sig 114 bytes
 * @return As mp_crypto_ed448_sign. 0 when priv_out overlaps priv
 */
unsigned int mp_crypto_ed448_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key;
	mp_crypto_ed448_ws *ws;
	unsigned int ret;

	if(!priv || !priv_out || !sig || (len && !msg))
		return(0);
	if(_overlap(priv, priv_out, MP_CRYPTO_ED448_PRIV))
		return(0);
	key = mp_crypto_ed448_ws_take(&ws);
	ret = _sign_locked(ws, priv, priv_out, msg, len, NULL, 0, sig);
	mp_crypto_ed448_wipe(ws);
	mp_crypto_ed448_ws_give(ws, key);
	return(ret);
}

static mp_bool_t _verify_locked(mp_crypto_ed448_ws *ws, const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen, const void *ctx, unsigned int ctxlen) {
	const uint8_t *in = sig;
	uint8_t h[114], k[57], left[57], right[57], dom[265];
	unsigned int domlen = 0;

	if(!pub || !sig || siglen != MP_CRYPTO_ED448_SIG || (len && !msg))
		return(NO);
	if(!_dom4(dom, &domlen, ctx, ctxlen))
		return(NO);
	if(!mp_crypto_ed448_lt_L(in + 57))
		return(NO);
	mp_crypto_ed448_ready(ws);
	if(!mp_crypto_ed448_decode(ws, &ws->A, pub) || !mp_crypto_ed448_decode(ws, &ws->R, in))
		return(NO);
	_shake114(h, dom, domlen, in, 57, pub, 57, len ? msg : NULL, len);
	mp_crypto_ed448_reduce(k, h, 114);
	mp_crypto_ed448_scalarmult(ws, &ws->P, in + 57, &ws->base);
	mp_crypto_ed448_scalarmult(ws, &ws->acc, k, &ws->A);
	mp_crypto_ed448_add(ws, &ws->Q, &ws->acc, &ws->R);
	mp_crypto_ed448_double(ws, &ws->P, &ws->P);
	mp_crypto_ed448_double(ws, &ws->P, &ws->P);
	mp_crypto_ed448_double(ws, &ws->Q, &ws->Q);
	mp_crypto_ed448_double(ws, &ws->Q, &ws->Q);
	mp_crypto_ed448_encode(ws, left, &ws->P);
	mp_crypto_ed448_encode(ws, right, &ws->Q);
	mp_crypto_wipe(h, sizeof(h));
	mp_crypto_wipe(k, sizeof(k));
	mp_crypto_wipe(dom, sizeof(dom));
	return(memcmp(left, right, 57) == 0 ? YES : NO);
}

/**
 * @brief Check a signature with an explicit context
 * @param[in] pub 57 bytes
 * @param[in] msg Message
 * @param[in] len Bytes of msg
 * @param[in] sig 114 bytes
 * @param[in] siglen Must be 114
 * @param[in] ctx Context
 * @param[in] ctxlen At most 255
 * @return YES when it checks
 */
mp_bool_t mp_crypto_ed448_verify_ctx(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen, const void *ctx, unsigned int ctxlen) {
	mp_crypto_lock_t key;
	mp_crypto_ed448_ws *ws;
	mp_bool_t ret;

	key = mp_crypto_ed448_ws_take(&ws);
	ret = _verify_locked(ws, pub, msg, len, sig, siglen, ctx, ctxlen);
	mp_crypto_ed448_wipe(ws);
	mp_crypto_ed448_ws_give(ws, key);
	return(ret);
}

/**
 * @brief Check a signature, empty context
 * @param[in] pub 57 bytes
 * @param[in] msg Message
 * @param[in] len Bytes of msg
 * @param[in] sig 114 bytes
 * @param[in] siglen Must be 114
 * @return YES when it checks
 */
mp_bool_t mp_crypto_ed448_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	return(mp_crypto_ed448_verify_ctx(pub, msg, len, sig, siglen, NULL, 0));
}

/**@}*/

#endif
