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

#ifdef SUPPORT_COMMON_CRYPTO_KEM_HQC

#include <crypto/ct.h>
#ifdef SUPPORT_COMMON_CRYPTO_RNG
#include <crypto/rng.h>
#else
#include <stdio.h>
/* This translation unit has no RNG module. Firmware builds define
 * SUPPORT_COMMON_CRYPTO_RNG and call that module instead. */
#ifdef MP_HOST_TEST
static int _hqc_rng_fail;
#endif
mp_ret_t mp_crypto_rng_bytes(void *out, unsigned int size) {
	FILE *f;
	size_t n;

#ifdef MP_HOST_TEST
	if(_hqc_rng_fail || !out || !size)
		return(FALSE);
#else
	if(!out || !size)
		return(FALSE);
#endif
	f = fopen("/dev/urandom", "rb");
	if(!f)
		return(FALSE);
	n = fread(out, 1, size, f);
	fclose(f);
	return(n == size ? TRUE : FALSE);
}
#endif
#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonHqc HQC

@ingroup mpCommon

@brief Code-based key encapsulation, HQC specification v5.1

MP_CRYPTO_HQC_LEVEL selects HQC-1, HQC-3 or HQC-5. Vectors live in the
ring of binary polynomials modulo x^n-1. A product by a secret sparse
polynomial rotates the dense operand once per secret position: the position
picks the word with a scan, never with an index, and the bit offset is a
pair of 32-bit shifts. A 64-bit variable shift is what a 32-bit compiler
splits with a branch. Field multiplication is bit-serial over GF(2^8) with
reduction polynomial 0x11B. The exponent table is the powers of 3 and is
indexed only by public exponents. Rejection sampling of x and y always
reads 4*omega candidates, so the number of squeezes does not depend on the
seed. Exhaustion fails key generation and triggers implicit rejection
when regenerating a support during decapsulation.
Encryption sampling, the Reed-Solomon decoder and the Reed-Muller decoder
also run a fixed number of steps. The Reed-Muller peak sets bit 7 only when
the peak value is strictly positive. Each workspace holds one copy of the
scratch. MP_CRYPTO_HQC_SLOTS of them run at once; a caller waits for a free one.

@{
*/

#include "param.h"

struct _hqc_ws {
	uint64_t v0[_NW], v1[_NW], v2[_NW], v3[_NW];
	uint64_t ext[_NW + 1u];
	mp_crypto_shake256_t xof;
	uint32_t sup[_OMEGA_R], sup2[_OMEGA_R];
	uint8_t bytes[MP_CRYPTO_HQC_CT];
	uint8_t bytes2[MP_CRYPTO_HQC_CT];
	uint8_t samp[_SAMP_N];
#ifdef MP_CRYPTO_SCA
	uint64_t sca_acc[_NW];
	uint64_t sca_rot[_NW];
	uint64_t sca_s0[_NW];
	uint64_t sca_s1[_NW];
	uint64_t sca_hot[2][64];
	uint32_t rm_a[2][128];
	uint32_t rm_b[2][128];
	uint8_t sca_rnd[2][_SCA_STREAM];
#if MP_CRYPTO_SCA_SHUFFLE
	uint16_t sca_perm[_SCA_PERM];
#endif
	int sca_mul_probe;
#endif
};

#ifdef MP_CRYPTO_SCA
static struct _hqc_ws _hqc_ws[MP_CRYPTO_HQC_SLOTS] = {
	{ .sca_mul_probe = 1 },
#if MP_CRYPTO_HQC_SLOTS > 1
	{ .sca_mul_probe = 1 },
#endif
#if MP_CRYPTO_HQC_SLOTS > 2
	{ .sca_mul_probe = 1 },
#endif
#if MP_CRYPTO_HQC_SLOTS > 3
	{ .sca_mul_probe = 1 },
#endif
};
#else
static struct _hqc_ws _hqc_ws[MP_CRYPTO_HQC_SLOTS];
#endif
MP_CRYPTO_POOL(_hqc_pool, MP_CRYPTO_HQC_SLOTS);
typedef char _hqc_ws_fits[(sizeof(struct _hqc_ws) <= MP_CRYPTO_HQC_SCRATCH) ? 1 : -1];

#ifdef MP_CRYPTO_SCA
static mp_ret_t _hqc_keypair_sca(struct _hqc_ws *ws, const void *seed, unsigned int seedlen, void *priv, void *pub);
#if MP_CRYPTO_SCA_ENCAPS
static unsigned int _hqc_encaps_sca(struct _hqc_ws *ws, const void *pub, const void *coins, unsigned int coinslen, uint8_t *ss, uint8_t *ct);
static unsigned int _hqc_encaps_rng_sca(struct _hqc_ws *ws, const void *pub, uint8_t *ss, uint8_t *ct);
#endif
static mp_bool_t _hqc_decaps_sca(struct _hqc_ws *ws, void *priv, void *priv_out, const void *ct, unsigned int ctlen, uint8_t *ss);
#endif

static void _wipe(struct _hqc_ws *ws) {
	mp_crypto_wipe(ws->v0, sizeof(ws->v0));
	mp_crypto_wipe(ws->v1, sizeof(ws->v1));
	mp_crypto_wipe(ws->v2, sizeof(ws->v2));
	mp_crypto_wipe(ws->v3, sizeof(ws->v3));
	mp_crypto_wipe(ws->ext, sizeof(ws->ext));
	mp_crypto_wipe(ws->sup, sizeof(ws->sup));
	mp_crypto_wipe(ws->sup2, sizeof(ws->sup2));
	mp_crypto_wipe(ws->bytes, sizeof(ws->bytes));
	mp_crypto_wipe(ws->bytes2, sizeof(ws->bytes2));
	mp_crypto_wipe(ws->samp, sizeof(ws->samp));
	mp_crypto_wipe(&ws->xof, sizeof(ws->xof));
}

#include "code.c"

#include "vec.c"

#ifdef MP_HOST_TEST
/* Only host tests may replace the rejection stream. */
static enum {
	_HQC_EXHAUST_NONE, _HQC_EXHAUST_Y, _HQC_EXHAUST_X, _HQC_EXHAUST_DECRYPT
} _hqc_test_exhaust;

/* Unmasked decaps regenerates ek on a full stream, then resamples y on a
 * short one. Masked decaps has one full stream for both and sets this. */
static int _hqc_test_full_poison;

static int _hqc_test_stream(uint8_t *buf, unsigned n) {
	unsigned i, accepted;

	if(_hqc_test_exhaust == _HQC_EXHAUST_NONE)
		return(0);
	if(_hqc_test_exhaust == _HQC_EXHAUST_DECRYPT && n == _SAMP_N && !_hqc_test_full_poison)
		return(0);
	accepted = _OMEGA - 1u + (_hqc_test_exhaust == _HQC_EXHAUST_X);
	memset(buf, 0xff, n);
	for(i = 0; i < accepted; i++) {
		buf[3u * i] = (uint8_t)i;
		buf[3u * i + 1u] = 0;
		buf[3u * i + 2u] = 0;
	}
	if(_hqc_test_exhaust == _HQC_EXHAUST_Y && n == _SAMP_N) {
		buf += 3u * _TRIALS;
		for(i = 0; i < _OMEGA; i++) {
			buf[3u * i] = (uint8_t)i;
			buf[3u * i + 1u] = 0;
			buf[3u * i + 2u] = 0;
		}
	}
	return(1);
}
#endif

static uint32_t _pke_keygen(struct _hqc_ws *ws, uint8_t *ek, const uint8_t seed_pke[32], uint8_t seed_dk[32]) {
	uint8_t ikm[64];
	uint32_t bad;
	unsigned base;

	_hash_i(ikm, seed_pke);
	memcpy(seed_dk, ikm, 32);
	_xof_init(ws, ikm, 32);
	_squeeze(ws, ws->samp, sizeof(ws->samp));
#ifdef MP_HOST_TEST
	_hqc_test_stream(ws->samp, sizeof(ws->samp));
#endif
	bad = _take1(ws->sup, _OMEGA, ws->samp, &base);
	bad |= _take1_from(ws->sup2, _OMEGA, ws->samp, sizeof(ws->samp), base);
	memset(ws->v2, 0, _NW * 8u);
	_xor_support(ws->v2, ws->sup, _OMEGA);
	memset(ws->v3, 0, _NW * 8u);
	_xor_support(ws->v3, ws->sup2, _OMEGA);
	_xof_init(ws, ikm + 32, 32);
	_random(ws, ws->v0);
	_mul(ws, ws->v1, ws->v0, ws->sup, _OMEGA);
	_xor(ws->v1, ws->v1, ws->v3);
	memcpy(ek, ikm + 32, 32);
	_store(ek + 32, _VEC_N, ws->v1);
	mp_crypto_wipe(ikm, sizeof(ikm));
	return(bad);
}

static void _pke_encrypt(struct _hqc_ws *ws, uint8_t *uv, const uint8_t *m, const uint8_t theta[32], const uint8_t *ek) {
	_load(ws->v1, ek + 32, _VEC_N);
	_xof_init(ws, ek, 32);
	_random(ws, ws->v0);
	_xof_init(ws, theta, 32);
	_sample2(ws, ws->v2, ws->sup, _OMEGA_R);
	_sample2(ws, ws->v3, ws->sup2, _OMEGA_E);
	_support2(ws, ws->sup2, _OMEGA_R);
	_mul(ws, ws->v0, ws->v0, ws->sup, _OMEGA_R);
	_xor_support(ws->v0, ws->sup2, _OMEGA_R);
	_mul(ws, ws->v1, ws->v1, ws->sup, _OMEGA_R);
	_xor(ws->v1, ws->v1, ws->v3);
	_trunc(ws->v1);
	_code_encode(ws->v2, m);
	_xor_words(ws->v1, ws->v1, ws->v2, _N1N2W);
	_store(uv, _VEC_N, ws->v0);
	_store(uv + _VEC_N, _VEC_N1N2, ws->v1);
}

static uint32_t _pke_decrypt(struct _hqc_ws *ws, uint8_t *m, const uint8_t seed_dk[32], const uint8_t *ct) {
	uint32_t bad;

	_load(ws->v0, ct, _VEC_N);
	_load(ws->v1, ct + _VEC_N, _VEC_N1N2);
	_xof_init(ws, seed_dk, 32);
	_squeeze(ws, ws->samp, _TRIALS * 3u);
#ifdef MP_HOST_TEST
	_hqc_test_stream(ws->samp, _TRIALS * 3u);
#endif
	bad = _take1(ws->sup, _OMEGA, ws->samp, 0);
	memset(ws->v2, 0, _NW * 8u);
	_xor_support(ws->v2, ws->sup, _OMEGA);
	_mul(ws, ws->v2, ws->v0, ws->sup, _OMEGA);
	_trunc(ws->v2);
	_xor_words(ws->v2, ws->v2, ws->v1, _N1N2W);
	_code_decode(m, ws->v2);
	return(bad);
}

/* 1 when the buffers differ. Every byte is read. */
static uint32_t _fold(const uint8_t *a, const uint8_t *b, unsigned n) {
	unsigned i;
	uint32_t d = 0;

	for(i = 0; i < n; i++)
		d = mp_ct_barrier(d | (uint32_t)(a[i] ^ b[i]));
	return(mp_ct_neq(d, 0));
}

/* Same predicate, opposite direction, with a rotate so it is not the same
 * reduction as _fold. One skipped pass cannot force both results to zero. */
static uint32_t _fold_rot(const uint8_t *a, const uint8_t *b, unsigned n) {
	unsigned i;
	uint32_t d = 0;

	for(i = n; i-- > 0u;)
		d = mp_ct_barrier((d << 1) | (d >> 31) | (uint32_t)(a[i] ^ b[i]));
	return(mp_ct_neq(d, 0));
}

static int _hqc_overlap(const void *a, unsigned an, const void *b, unsigned bn) {
	uintptr_t x = (uintptr_t)a, y = (uintptr_t)b;

	return(x <= y ? y - x < an : x - y < bn);
}

#ifdef MP_CRYPTO_SCA
__attribute__((unused))
#endif
static mp_ret_t _hqc_keypair_locked(struct _hqc_ws *ws, const void *seed, unsigned int seedlen, void *priv, void *pub) {
	const uint8_t *in = seed;
	uint8_t *pk = pub;
	uint8_t *sk = priv;
	uint8_t seed_pke[32], seed_dk[32];
	uint32_t bad;

	if(!seed || !priv || !pub || seedlen < MP_CRYPTO_HQC_SEED)
		return(FALSE);
	_xof_dom(ws, in, 32, (uint8_t)_K);
	_squeeze(ws, seed_pke, 32);
	bad = mp_ct_public(_pke_keygen(ws, ws->bytes, seed_pke, seed_dk));
	if(bad == 0) {
		memcpy(pk, ws->bytes, MP_CRYPTO_HQC_PUB);
		memcpy(sk, in, 32);
	}
	mp_crypto_wipe(seed_pke, sizeof(seed_pke));
	mp_crypto_wipe(seed_dk, sizeof(seed_dk));
	_wipe(ws);
	return(bad == 0 ? TRUE : FALSE);
}

/**
 * @brief Build an HQC key pair
 * @param[in] seed seed_kem, MP_CRYPTO_HQC_SEED bytes
 * @param[in] seedlen Length of seed
 * @param[out] priv MP_CRYPTO_HQC_PRIV bytes
 * @param[in] privsize Bytes available at priv, at least MP_CRYPTO_HQC_PRIV
 * @param[out] pub MP_CRYPTO_HQC_PUB bytes
 * @param[in] pubsize Bytes available at pub, at least MP_CRYPTO_HQC_PUB
 * @return FALSE on invalid arguments, exhausted sampling, unavailable masks, or overlapping buffers
 */
mp_ret_t mp_crypto_hqc_keypair(const void *seed, unsigned int seedlen, void *priv, unsigned int privsize, void *pub, unsigned int pubsize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _hqc_ws *ws;
	mp_ret_t ret;

	if(!seed || !priv || !pub || seedlen < MP_CRYPTO_HQC_SEED || privsize < MP_CRYPTO_HQC_PRIV || pubsize < MP_CRYPTO_HQC_PUB)
		return(FALSE);
	if(_hqc_overlap(seed, MP_CRYPTO_HQC_SEED, priv, MP_CRYPTO_HQC_PRIV)
		|| _hqc_overlap(seed, MP_CRYPTO_HQC_SEED, pub, MP_CRYPTO_HQC_PUB)
		|| _hqc_overlap(priv, MP_CRYPTO_HQC_PRIV, pub, MP_CRYPTO_HQC_PUB))
		return(FALSE);
	key = mp_crypto_pool_take(&_hqc_pool, &slot);
	ws = &_hqc_ws[slot];
#ifdef MP_CRYPTO_SCA
	ret = _hqc_keypair_sca(ws, seed, seedlen, priv, pub);
#else
	ret = _hqc_keypair_locked(ws, seed, seedlen, priv, pub);
#endif
	mp_crypto_pool_give(&_hqc_pool, slot, key);
	return(ret);
}

#if defined(MP_CRYPTO_SCA) && MP_CRYPTO_SCA_ENCAPS
__attribute__((unused))
#endif
static unsigned int _hqc_encaps_locked(struct _hqc_ws *ws, const void *pub, const void *coins, unsigned int coinslen, uint8_t *ss, uint8_t *ct) {
	const uint8_t *in = coins;
	uint8_t H[32], Ktheta[64];

	if(!pub || !coins || !ss || !ct || coinslen < MP_CRYPTO_HQC_COINS)
		return(0);
	_hash_h(H, pub);
	_hash_g(Ktheta, H, in, in + _K);
	_pke_encrypt(ws, ct, in, Ktheta + 32, pub);
	memcpy(ct + _VEC_N + _VEC_N1N2, in + _K, MP_CRYPTO_HQC_SALT);
	memcpy(ss, Ktheta, 32);
	mp_crypto_wipe(H, sizeof(H));
	mp_crypto_wipe(Ktheta, sizeof(Ktheta));
	_wipe(ws);
	return(MP_CRYPTO_HQC_CT);
}

/**
 * @brief Encapsulate under an HQC public key
 * @param[in] pub MP_CRYPTO_HQC_PUB bytes
 * @param[in] publen Length of pub, exactly MP_CRYPTO_HQC_PUB
 * @param[in] coins Message then salt
 * @param[in] coinslen Length of coins
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_HQC_SS
 * @param[out] ct Ciphertext
 * @param[in] ctsize Bytes available at ct, at least MP_CRYPTO_HQC_CT
 * @return The ciphertext length, or 0 when a length is wrong or an input overlaps an output
 */
unsigned int mp_crypto_hqc_encaps(const void *pub, unsigned int publen, const void *coins, unsigned int coinslen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _hqc_ws *ws;
	unsigned int ret;

	if(!pub || !coins || !ss || !ct || publen != MP_CRYPTO_HQC_PUB || coinslen < MP_CRYPTO_HQC_COINS || sssize < MP_CRYPTO_HQC_SS || ctsize < MP_CRYPTO_HQC_CT)
		return(0);
	if(_hqc_overlap(pub, MP_CRYPTO_HQC_PUB, ss, MP_CRYPTO_HQC_SS)
		|| _hqc_overlap(pub, MP_CRYPTO_HQC_PUB, ct, MP_CRYPTO_HQC_CT)
		|| _hqc_overlap(coins, MP_CRYPTO_HQC_COINS, ss, MP_CRYPTO_HQC_SS)
		|| _hqc_overlap(coins, MP_CRYPTO_HQC_COINS, ct, MP_CRYPTO_HQC_CT)
		|| _hqc_overlap(ss, MP_CRYPTO_HQC_SS, ct, MP_CRYPTO_HQC_CT))
		return(0);
	key = mp_crypto_pool_take(&_hqc_pool, &slot);
	ws = &_hqc_ws[slot];
#if defined(MP_CRYPTO_SCA) && MP_CRYPTO_SCA_ENCAPS
	ret = _hqc_encaps_sca(ws, pub, coins, coinslen, ss, ct);
#else
	ret = _hqc_encaps_locked(ws, pub, coins, coinslen, ss, ct);
#endif
	mp_crypto_pool_give(&_hqc_pool, slot, key);
	return(ret);
}

/**
 * @brief Encapsulate, drawing the coins
 * @param[in] pub MP_CRYPTO_HQC_PUB bytes
 * @param[in] publen Length of pub, exactly MP_CRYPTO_HQC_PUB
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_HQC_SS
 * @param[out] ct Ciphertext
 * @param[in] ctsize Bytes available at ct, at least MP_CRYPTO_HQC_CT
 * @return The ciphertext length, or 0 when a length is wrong, a buffer overlaps, or a draw fails
 */
unsigned int mp_crypto_hqc_encaps_rng(const void *pub, unsigned int publen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _hqc_ws *ws;
	unsigned int ret;

	if(!pub || !ss || !ct || publen != MP_CRYPTO_HQC_PUB || sssize < MP_CRYPTO_HQC_SS || ctsize < MP_CRYPTO_HQC_CT)
		return(0);
	if(_hqc_overlap(pub, MP_CRYPTO_HQC_PUB, ss, MP_CRYPTO_HQC_SS)
		|| _hqc_overlap(pub, MP_CRYPTO_HQC_PUB, ct, MP_CRYPTO_HQC_CT)
		|| _hqc_overlap(ss, MP_CRYPTO_HQC_SS, ct, MP_CRYPTO_HQC_CT))
		return(0);
	key = mp_crypto_pool_take(&_hqc_pool, &slot);
	ws = &_hqc_ws[slot];
#if defined(MP_CRYPTO_SCA) && MP_CRYPTO_SCA_ENCAPS
	ret = _hqc_encaps_rng_sca(ws, pub, ss, ct);
#else
	{
		uint8_t coins[MP_CRYPTO_HQC_COINS];

		if(mp_crypto_rng_bytes(coins, sizeof(coins)) != TRUE)
			ret = 0;
		else
			ret = _hqc_encaps_locked(ws, pub, coins, sizeof(coins), ss, ct);
		mp_crypto_wipe(coins, sizeof(coins));
	}
#endif
	mp_crypto_pool_give(&_hqc_pool, slot, key);
	return(ret);
}

__attribute__((unused))
static mp_bool_t _hqc_decaps_locked(struct _hqc_ws *ws, const void *priv, void *priv_out, const void *ct, unsigned int ctlen, uint8_t *ss) {
	const uint8_t *sk = priv;
	const uint8_t *in = ct;
	uint8_t seed_pke[32], seed_dk[32], sigma[32], m[32], salt[16];
	uint8_t H[32], Ktheta[64], Kbar[32];
	uint32_t sample, bad, bad2, acc;
	unsigned i;

	if(!priv || !ct || !ss || ctlen != MP_CRYPTO_HQC_CT)
		return(NO);
	memcpy(salt, in + _VEC_N + _VEC_N1N2, MP_CRYPTO_HQC_SALT);
	_xof_dom(ws, sk, 32, (uint8_t)_K);
	_squeeze(ws, seed_pke, 32);
	_squeeze(ws, sigma, _K);
	sample = mp_ct_barrier(_pke_keygen(ws, ws->bytes, seed_pke, seed_dk));
	sample = mp_ct_barrier(sample | _pke_decrypt(ws, m, seed_dk, in));
	_hash_h(H, ws->bytes);
	_hash_g(Ktheta, H, m, salt);
	_hash_j(Kbar, H, sigma, in, in + _VEC_N, salt);
	_pke_encrypt(ws, ws->bytes2, m, Ktheta + 32, ws->bytes);
	bad = mp_ct_barrier(sample | _fold(ws->bytes2, in, _VEC_N));
	bad = mp_ct_barrier(bad | _fold(ws->bytes2 + _VEC_N, in + _VEC_N, _VEC_N1N2));
	bad = mp_ct_barrier(bad | _fold(salt, in + _VEC_N + _VEC_N1N2, MP_CRYPTO_HQC_SALT));
	bad2 = mp_ct_barrier(sample | _fold_rot(ws->bytes2, in, _VEC_N));
	bad2 = mp_ct_barrier(bad2 | _fold_rot(ws->bytes2 + _VEC_N, in + _VEC_N, _VEC_N1N2));
	bad2 = mp_ct_barrier(bad2 | _fold_rot(salt, in + _VEC_N + _VEC_N1N2, MP_CRYPTO_HQC_SALT));
	/* Both reductions must accept. A skipped compare leaves a zero mask. */
	acc = mp_ct_barrier(mp_ct_mask(mp_ct_is_zero(bad)) & mp_ct_mask(mp_ct_is_zero(bad2)));
	for(i = 0; i < 32u; i++)
		ss[i] = (uint8_t)mp_ct_select(acc, Ktheta[i], Kbar[i]);
	mp_crypto_wipe(seed_pke, sizeof(seed_pke));
	mp_crypto_wipe(seed_dk, sizeof(seed_dk));
	mp_crypto_wipe(sigma, sizeof(sigma));
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(H, sizeof(H));
	mp_crypto_wipe(Ktheta, sizeof(Ktheta));
	mp_crypto_wipe(Kbar, sizeof(Kbar));
	_wipe(ws);
	if(priv_out)
		memcpy(priv_out, priv, MP_CRYPTO_HQC_PRIV);
	return(YES);
}

/**
 * @brief Decapsulate an HQC ciphertext
 * @param[in,out] priv MP_CRYPTO_HQC_PRIV bytes
 * @param[in] privlen Length of priv, exactly MP_CRYPTO_HQC_PRIV
 * @param[in] ct Ciphertext
 * @param[in] ctlen Length of ct
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_HQC_SS
 * @return YES when ctlen matches
 */
mp_bool_t mp_crypto_hqc_decaps(void *priv, unsigned int privlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _hqc_ws *ws;
	mp_bool_t ret;

	if(!priv || !ct || !ss || privlen != MP_CRYPTO_HQC_PRIV || ctlen != MP_CRYPTO_HQC_CT || sssize < MP_CRYPTO_HQC_SS)
		return(NO);
	if(_hqc_overlap(priv, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT)
		|| _hqc_overlap(priv, MP_CRYPTO_HQC_PRIV, ss, MP_CRYPTO_HQC_SS)
		|| _hqc_overlap(ct, MP_CRYPTO_HQC_CT, ss, MP_CRYPTO_HQC_SS))
		return(NO);
	key = mp_crypto_pool_take(&_hqc_pool, &slot);
	ws = &_hqc_ws[slot];
#ifdef MP_CRYPTO_SCA
	ret = _hqc_decaps_sca(ws, priv, 0, ct, ctlen, ss);
#else
	ret = _hqc_decaps_locked(ws, priv, 0, ct, ctlen, ss);
#endif
	mp_crypto_pool_give(&_hqc_pool, slot, key);
	return(ret);
}

/**
 * @brief Decapsulate and write the private key to another buffer
 * @param[in] priv MP_CRYPTO_HQC_PRIV bytes, not modified
 * @param[in] privlen Length of priv, exactly MP_CRYPTO_HQC_PRIV
 * @param[out] priv_out Copy of priv (refreshed shares in a masked build)
 * @param[in] privoutsize Bytes available at priv_out, at least MP_CRYPTO_HQC_PRIV
 * @param[in] ct Ciphertext
 * @param[in] ctlen Length of ct
 * @param[out] ss 32-byte shared secret, disjoint from both key buffers
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_HQC_SS
 * @return NO without writing if the key buffers overlap, ss overlaps either
 * key buffer, another argument is invalid, or the mask generator fails
 */
mp_bool_t mp_crypto_hqc_decaps_to(void *priv, unsigned int privlen, void *priv_out, unsigned int privoutsize, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _hqc_ws *ws;
	mp_bool_t ret;

	if(!priv || !priv_out || !ss || privlen != MP_CRYPTO_HQC_PRIV || privoutsize < MP_CRYPTO_HQC_PRIV || sssize < MP_CRYPTO_HQC_SS)
		return(NO);
	if(_hqc_overlap(priv, MP_CRYPTO_HQC_PRIV, priv_out, MP_CRYPTO_HQC_PRIV)
		|| _hqc_overlap(priv, MP_CRYPTO_HQC_PRIV, ss, MP_CRYPTO_HQC_SS)
		|| _hqc_overlap(priv_out, MP_CRYPTO_HQC_PRIV, ss, MP_CRYPTO_HQC_SS))
		return(NO);
	key = mp_crypto_pool_take(&_hqc_pool, &slot);
	ws = &_hqc_ws[slot];
#ifdef MP_CRYPTO_SCA
	ret = _hqc_decaps_sca(ws, priv, priv_out, ct, ctlen, ss);
#else
	ret = _hqc_decaps_locked(ws, priv, priv_out, ct, ctlen, ss);
#endif
	mp_crypto_pool_give(&_hqc_pool, slot, key);
	return(ret);
}

static mp_bool_t _hqc_decaps_fuse_locked(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss) {
	static mp_bool_t said;

	if(!ss || !ct || ctlen != MP_CRYPTO_HQC_CT)
		return(NO);
#ifdef MP_ARCH_HQC
	mp_bool_t ok;

#ifdef SUPPORT_COMMON_CRYPTO_FUSE
	if(mp_crypto_fuse_check(fuse, MP_CRYPTO_FUSE_HQC) != YES)
		return(NO);
#endif
	ok = mp_arch_hqc_decaps_fuse(fuse, wrapped, wrappedlen, ct, ctlen, ss);
	if(ok != YES && __atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO) {
		mp_printk("HQC: the accelerator refused the fuse");
	}
	return(ok);
#else
	(void)fuse;
	(void)wrapped;
	(void)wrappedlen;
	if(__atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO) {
		mp_printk("HQC: this build has no fuse");
	}
	return(NO);
#endif
}

/**
 * @brief Decapsulate with a fuse slot
 * @param[in] fuse Slot of role MP_CRYPTO_FUSE_HQC
 * @param[in] wrapped Blob the arch defines
 * @param[in] wrappedlen Byte length of wrapped
 * @param[in] ct Ciphertext
 * @param[in] ctlen Length of ct
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_HQC_SS
 * @return NO when this series has no HQC accelerator
 */
mp_bool_t mp_crypto_hqc_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	if(sssize < MP_CRYPTO_HQC_SS)
		return(NO);
	return(_hqc_decaps_fuse_locked(fuse, wrapped, wrappedlen, ct, ctlen, ss));
}

#ifdef MP_CRYPTO_SCA
#include "mask.c"
#endif

/**@}*/

#endif
