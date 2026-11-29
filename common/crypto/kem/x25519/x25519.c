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

#ifdef SUPPORT_COMMON_CRYPTO_KEM_X25519

#include <crypto/ct.h>
#include <crypto/mask.h>

/**
@defgroup mpCommonX25519 X25519 KEM

@ingroup mpCommon

@brief DHKEM(X25519, HKDF-SHA256), RFC 9180 and RFC 7748

The ladder always runs from bit 254 down to bit 0 and swaps through a mask.
The swap bit is hidden from the compiler: a visible 0 or 1 becomes a branch.
The shared secret is mp_crypto_dhkem() with SHA-256 and suite 0x0020.
A field element is eight little-endian words. Reduction is a fixed sequence
of adds, so a secret coordinate never selects a branch or a table entry.
One ladder runs at a time.
With MP_CRYPTO_SCA the same ladder starts from (λu : λ), λ a fresh non-zero
field element. Each step, after the swap, multiplies (X2, Z2) by a new
non-zero λ and (X3, Z3) by a new μ: four field multiplications, drawn from
the mask generator. The scalar is split one word at a time and clamped on
those shares, never recombined. Before each of the 255 bits the 32-bit word
that holds it is refreshed, one mask word, and the swap is two cswaps, share
then share. k + r*order is not used, so a twist or low-order input still
matches RFC 7748. No entropy fails the operation and nothing is written.
The fuse path is unchanged.

@{
*/

#define _A24 121665u

typedef struct {
	uint32_t v[8];
} _fe;

/** p = 2^255 - 19 */
static const uint32_t _p[8] = {
	0xffffffedU, 0xffffffffU, 0xffffffffU, 0xffffffffU,
	0xffffffffU, 0xffffffffU, 0xffffffffU, 0x7fffffffU
};

/** p-2, little-endian, for the inversion chain */
static const uint8_t _pm2[32] = {
	0xeb, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f
};

static const uint8_t _base[32] = { 9 };

static const uint8_t _suite[5] = { 'K', 'E', 'M', 0x00, 0x20 };

static void _copy(_fe *o, const _fe *a) {
	int i;

	for(i = 0; i < 8; i++)
		o->v[i] = a->v[i];
}

static void _zero(_fe *o) {
	int i;

	for(i = 0; i < 8; i++)
		o->v[i] = 0;
}

static void _set1(_fe *o) {
	_zero(o);
	o->v[0] = 1;
}

static void _cmov(_fe *dst, const _fe *src, uint32_t bit) {
	uint32_t mask = mp_ct_mask(bit);
	int i;

	for(i = 0; i < 8; i++)
		dst->v[i] ^= mask & (dst->v[i] ^ src->v[i]);
}

static void _cswap(_fe *a, _fe *b, uint32_t bit) {
	uint32_t mask = mp_ct_mask(bit);
	int i;

	for(i = 0; i < 8; i++) {
		uint32_t t = mask & (a->v[i] ^ b->v[i]);

		a->v[i] ^= t;
		b->v[i] ^= t;
	}
}

/**
 * 38 = 2^5 + 2^2 + 2^1. A 64-bit multiply by 38 is UMLAL on Cortex-M3, and
 * GCC turns the plain shifts back into that multiply. Each half is shifted
 * as a 32-bit word, with a barrier so the pieces are not fused.
 */
static uint64_t _times38(uint64_t c) {
	uint32_t lo = mp_ct_barrier((uint32_t)c);
	uint32_t hi = mp_ct_barrier((uint32_t)(c >> 32));
	uint64_t s = 0;

	s += (uint64_t)mp_ct_barrier(lo << 5);
	s += (uint64_t)mp_ct_barrier(lo >> 27) << 32;
	s += (uint64_t)mp_ct_barrier(lo << 2);
	s += (uint64_t)mp_ct_barrier(lo >> 30) << 32;
	s += (uint64_t)mp_ct_barrier(lo << 1);
	s += (uint64_t)mp_ct_barrier(lo >> 31) << 32;
	/* bits of the high half that land above bit 63 fall off, as in uint64 arithmetic */
	s += (uint64_t)mp_ct_barrier(hi << 5) << 32;
	s += (uint64_t)mp_ct_barrier(hi << 2) << 32;
	s += (uint64_t)mp_ct_barrier(hi << 1) << 32;
	return(s);
}

/** Fold a carry that stands for a multiple of 2^256, and 2^256 ≡ 38. */
static void _fold(_fe *o, uint64_t c) {
	int n, i;

	for(n = 0; n < 3; n++) {
		c = _times38(c);
		for(i = 0; i < 8; i++) {
			c += o->v[i];
			o->v[i] = (uint32_t)c;
			c >>= 32;
		}
	}
}

static void _add(_fe *o, const _fe *a, const _fe *b) {
	uint64_t c = 0;
	int i;

	for(i = 0; i < 8; i++) {
		c += (uint64_t)a->v[i] + b->v[i];
		o->v[i] = (uint32_t)c;
		c >>= 32;
	}
	_fold(o, c);
}

/**
 * o = a - b. The representative stays in 256 bits and congruent to the
 * difference modulo p. The borrow is a mask, not a branch.
 */
static void _sub(_fe *o, const _fe *a, const _fe *b) {
	uint32_t br = 0, br2 = 0;
	_fe t, u;
	int i;

	for(i = 0; i < 8; i++) {
		uint64_t s = (uint64_t)a->v[i] - b->v[i] - br;

		o->v[i] = (uint32_t)s;
		br = (uint32_t)((s >> 32) & 1u);
	}
	for(i = 0; i < 8; i++) {
		uint32_t dec = (i == 0) ? (38u & mp_ct_mask(br)) : 0u;
		uint64_t s = (uint64_t)o->v[i] - dec - br2;

		t.v[i] = (uint32_t)s;
		br2 = (uint32_t)((s >> 32) & 1u);
	}
	/* when the subtraction of 38 borrowed, add p back: that is t - (2^255 + 19) */
	{
		uint32_t br3 = 0;

		for(i = 0; i < 8; i++) {
			uint32_t dec = 0;

			if(i == 0)
				dec = 19;
			if(i == 7)
				dec = 0x80000000u;
			{
				uint64_t s = (uint64_t)t.v[i] - dec - br3;

				u.v[i] = (uint32_t)s;
				br3 = (uint32_t)((s >> 32) & 1u);
			}
		}
		(void)br3;
	}
	_copy(o, &t);
	_cmov(o, &u, br2);
}

static void _mul(_fe *o, const _fe *a, const _fe *b) {
	uint32_t t[16];
	uint64_t c;
	int i, j;

	for(i = 0; i < 16; i++)
		t[i] = 0;
	for(i = 0; i < 8; i++) {
		c = 0;
		for(j = 0; j < 8; j++) {
			c += (uint64_t)t[i + j] + mp_ct_mul(a->v[i], b->v[j]);
			t[i + j] = (uint32_t)c;
			c >>= 32;
		}
		t[i + 8] = (uint32_t)c;
	}
	c = 0;
	for(i = 0; i < 8; i++) {
		c += t[i] + _times38(t[i + 8]);
		o->v[i] = (uint32_t)c;
		c >>= 32;
	}
	_fold(o, c);
}

static void _sqr(_fe *o, const _fe *a) {
	_fe t;

	_copy(&t, a);
	_mul(o, &t, &t);
}

static void _mul_small(_fe *o, const _fe *a, uint32_t s) {
	uint64_t c = 0;
	int i;

	for(i = 0; i < 8; i++) {
		c += mp_ct_mul(a->v[i], s);
		o->v[i] = (uint32_t)c;
		c >>= 32;
	}
	_fold(o, c);
}

static void _canon(_fe *o) {
	int n, i;

	for(n = 0; n < 2; n++) {
		uint32_t t[8];
		uint32_t br = 0;
		uint32_t mask;

		for(i = 0; i < 8; i++) {
			uint64_t s = (uint64_t)o->v[i] - _p[i] - br;

			t[i] = (uint32_t)s;
			br = (uint32_t)((s >> 32) & 1u);
		}
		mask = mp_ct_mask(1u - br);
		for(i = 0; i < 8; i++)
			o->v[i] ^= mask & (o->v[i] ^ t[i]);
	}
}

static void _load(_fe *o, const uint8_t in[32]) {
	int i;

	for(i = 0; i < 8; i++) {
		o->v[i] = (uint32_t)in[i * 4]
			| ((uint32_t)in[i * 4 + 1] << 8)
			| ((uint32_t)in[i * 4 + 2] << 16)
			| ((uint32_t)in[i * 4 + 3] << 24);
	}
	o->v[7] &= 0x7fffffffu;
}

static void _store(uint8_t out[32], const _fe *a) {
	_fe t;
	int i;

	_copy(&t, a);
	_canon(&t);
	for(i = 0; i < 8; i++) {
		out[i * 4] = (uint8_t)t.v[i];
		out[i * 4 + 1] = (uint8_t)(t.v[i] >> 8);
		out[i * 4 + 2] = (uint8_t)(t.v[i] >> 16);
		out[i * 4 + 3] = (uint8_t)(t.v[i] >> 24);
	}
}

static void _inv(_fe *o, const _fe *a) {
	_fe r, s;
	int i;

	_set1(&r);
	for(i = 254; i >= 0; i--) {
		uint32_t bit = (_pm2[i >> 3] >> (i & 7)) & 1u;

		_sqr(&r, &r);
		_mul(&s, &r, a);
		_cmov(&r, &s, bit);
	}
	_copy(o, &r);
}

#ifdef MP_CRYPTO_SCA
/** λ in the field, not 0. A 255-bit draw is 0 or p only when it is 0 mod p. */
static void _lambda(_fe *o, mp_crypto_mask_rng_t *rng) {
	uint8_t b[32];
	_fe one;
	uint32_t z = 0, eq = 0;
	int i;

	mp_crypto_mask_fill(rng, b, 32);
	_load(o, b);
	for(i = 0; i < 8; i++) {
		z |= o->v[i];
		eq |= o->v[i] ^ _p[i];
	}
	_set1(&one);
	_cmov(o, &one, mp_ct_is_zero(z) | mp_ct_is_zero(eq));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(&one, sizeof(one));
}

/**
 * Swap when b0 XOR b1 is 1. The shares stay apart: one cswap, then the
 * other. The memory clobber stops the compiler turning that into one mask
 * of b0 XOR b1, which is the scalar bit.
 */
static void _cswap_sh(_fe *x2, _fe *z2, _fe *x3, _fe *z3, uint32_t b0, uint32_t b1) {
	_cswap(x2, x3, b0);
	_cswap(z2, z3, b0);
	__asm__ volatile("" ::: "memory");
	_cswap(x2, x3, b1);
	_cswap(z2, z3, b1);
}

/** (X : Z) = (λX : λZ), λ a fresh non-zero field element. */
static void _scale(_fe *x, _fe *z, mp_crypto_mask_rng_t *rng) {
	_fe lam;

	_lambda(&lam, rng);
	_mul(x, x, &lam);
	_mul(z, z, &lam);
	mp_crypto_wipe(&lam, sizeof(lam));
}

static void _k_split(mp_crypto_mask_rng_t *rng, uint32_t k0[8], uint32_t k1[8], const uint8_t scalar[32]) {
	int i;

	for(i = 0; i < 8; i++) {
		uint32_t v = (uint32_t)scalar[i * 4]
			| ((uint32_t)scalar[i * 4 + 1] << 8)
			| ((uint32_t)scalar[i * 4 + 2] << 16)
			| ((uint32_t)scalar[i * 4 + 3] << 24);

		k1[i] = mp_crypto_mask_word(rng);
		k0[i] = mp_ct_barrier(v ^ k1[i]);
	}
}

/**
 * AND with a public mask distributes over XOR. A forced 1 does not: that
 * bit is cleared in both shares, then XORed into share 0.
 */
static void _k_clamp(uint32_t k0[8], uint32_t k1[8]) {
	k0[0] &= 0xfffffff8u;
	k1[0] &= 0xfffffff8u;
	k0[7] &= 0x3fffffffu;
	k1[7] &= 0x3fffffffu;
	k0[7] ^= 0x40000000u;
}

/** The same share word would otherwise feed 32 bits. One fresh mask word per bit. */
static void _k_bit(mp_crypto_mask_rng_t *rng, uint32_t k0[8], uint32_t k1[8], int t, uint32_t *b0, uint32_t *b1) {
	unsigned int wi = (unsigned int)t >> 5;
	unsigned int bi = (unsigned int)t & 31u;
	uint32_t w[2];

	w[0] = k0[wi];
	w[1] = k1[wi];
	mp_crypto_mask_refresh(rng, w);
	k0[wi] = w[0];
	k1[wi] = w[1];
	*b0 = (w[0] >> bi) & 1u;
	*b1 = (w[1] >> bi) & 1u;
}
#endif

/**
 * Montgomery ladder. rng is the operation's generator when MP_CRYPTO_SCA is set.
 * The affine u stays in x1: the differential step multiplies by that u.
 * Masked steps scale both points after the swap. Each scalar bit is taken
 * from a word that was just refreshed. The swap bit is two shares.
 */
static void _ladder(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]
#ifdef MP_CRYPTO_SCA
	, mp_crypto_mask_rng_t *rng
#endif
) {
	_fe x1, x2, z2, x3, z3;
	_fe A, AA, B, BB, E, C, D, DA, CB, T;
#ifdef MP_CRYPTO_SCA
	uint32_t k0[8], k1[8];
	uint32_t prev[2] = { 0, 0 };
#else
	uint8_t k[32];
	uint32_t swap = 0;
#endif
	int t;

#ifdef MP_CRYPTO_SCA
	_k_split(rng, k0, k1, scalar);
	_k_clamp(k0, k1);
#else
	memcpy(k, scalar, 32);
	k[0] &= 248;
	k[31] &= 127;
	k[31] |= 64;
#endif
	_load(&x1, point);
#ifdef MP_CRYPTO_SCA
	{
		_fe lam;

		_lambda(&lam, rng);
		_mul(&x3, &x1, &lam);
		_copy(&z3, &lam);
		_copy(&x2, &lam);
		_zero(&z2);
		MP_CRYPTO_MASK_PROBE(x2.v[0]);
		MP_CRYPTO_MASK_PROBE(z3.v[0]);
		mp_crypto_wipe(&lam, sizeof(lam));
	}
#else
	_set1(&x2);
	_zero(&z2);
	_copy(&x3, &x1);
	_set1(&z3);
#endif
	for(t = 254; t >= 0; t--) {
#ifdef MP_CRYPTO_SCA
		uint32_t b0, b1;
		uint32_t s0, s1;

		_k_bit(rng, k0, k1, t, &b0, &b1);
		s0 = mp_ct_barrier(b0 ^ prev[0]);
		s1 = mp_ct_barrier(b1 ^ prev[1]);
		_cswap_sh(&x2, &z2, &x3, &z3, s0, s1);
		prev[0] = b0;
		prev[1] = b1;
		_scale(&x2, &z2, rng);
		_scale(&x3, &z3, rng);
#else
		uint32_t kt = (k[t >> 3] >> (t & 7)) & 1u;

		swap ^= kt;
		_cswap(&x2, &x3, swap);
		_cswap(&z2, &z3, swap);
		swap = kt;
#endif
		_add(&A, &x2, &z2);
		_sqr(&AA, &A);
		_sub(&B, &x2, &z2);
		_sqr(&BB, &B);
		_sub(&E, &AA, &BB);
		_add(&C, &x3, &z3);
		_sub(&D, &x3, &z3);
		_mul(&DA, &D, &A);
		_mul(&CB, &C, &B);
		_add(&T, &DA, &CB);
		_sqr(&x3, &T);
		_sub(&T, &DA, &CB);
		_sqr(&T, &T);
		_mul(&z3, &x1, &T);
		_mul(&x2, &AA, &BB);
		_mul_small(&T, &E, _A24);
		_add(&T, &AA, &T);
		_mul(&z2, &E, &T);
#ifdef MP_CRYPTO_SCA
		MP_CRYPTO_MASK_PROBE(x2.v[0]);
		MP_CRYPTO_MASK_PROBE(z2.v[0]);
#endif
	}
#ifdef MP_CRYPTO_SCA
	_cswap_sh(&x2, &z2, &x3, &z3, prev[0], prev[1]);
#else
	_cswap(&x2, &x3, swap);
	_cswap(&z2, &z3, swap);
#endif
	_inv(&T, &z2);
	_mul(&T, &x2, &T);
	_store(out, &T);
#ifdef MP_CRYPTO_SCA
	mp_crypto_wipe(k0, sizeof(k0));
	mp_crypto_wipe(k1, sizeof(k1));
	mp_crypto_wipe(prev, sizeof(prev));
#else
	mp_crypto_wipe(k, sizeof(k));
#endif
	mp_crypto_wipe(&x1, sizeof(x1));
	mp_crypto_wipe(&x2, sizeof(x2));
	mp_crypto_wipe(&z2, sizeof(z2));
	mp_crypto_wipe(&x3, sizeof(x3));
	mp_crypto_wipe(&z3, sizeof(z3));
	mp_crypto_wipe(&A, sizeof(A));
	mp_crypto_wipe(&AA, sizeof(AA));
	mp_crypto_wipe(&B, sizeof(B));
	mp_crypto_wipe(&BB, sizeof(BB));
	mp_crypto_wipe(&E, sizeof(E));
	mp_crypto_wipe(&C, sizeof(C));
	mp_crypto_wipe(&D, sizeof(D));
	mp_crypto_wipe(&DA, sizeof(DA));
	mp_crypto_wipe(&CB, sizeof(CB));
	mp_crypto_wipe(&T, sizeof(T));
}

/**
 * @brief X25519
 * @param[out] out 32-byte u-coordinate
 * @param[in] scalar 32-byte scalar, clamped here
 * @param[in] point 32-byte u-coordinate
 *
 * With MP_CRYPTO_SCA, a missing entropy source writes 32 zero bytes and
 * does not run the ladder.
 */
void mp_crypto_x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]) {
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t rng;

	if(mp_crypto_mask_start(&rng) != TRUE) {
		memset(out, 0, 32);
		return;
	}
	_ladder(out, scalar, point, &rng);
	mp_crypto_mask_stop(&rng);
#else
	_ladder(out, scalar, point);
#endif
}

/**
 * @brief Build an X25519 key pair
 * @param[in] seed 32-byte private key
 * @param[in] seedlen Length of seed
 * @param[out] priv The same 32 bytes
 * @param[in] privsize Bytes available at priv, at least MP_CRYPTO_X25519_PRIV
 * @param[out] pub The u-coordinate of the base point
 * @param[in] pubsize Bytes available at pub, at least MP_CRYPTO_X25519_PUB
 * @return FALSE when the seed is shorter than 32 bytes
 */
mp_ret_t mp_crypto_x25519_keypair(const void *seed, unsigned int seedlen, void *priv, unsigned int privsize, void *pub, unsigned int pubsize) {
	if(privsize < MP_CRYPTO_X25519_PRIV || pubsize < MP_CRYPTO_X25519_PUB)
		return(FALSE);
	if(!seed || !priv || !pub || seedlen < 32)
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_mask_rng_t rng;
		uint8_t pk[32];

		if(mp_crypto_mask_start(&rng) != TRUE)
			return(FALSE);
		_ladder(pk, seed, _base, &rng);
		mp_crypto_mask_stop(&rng);
		memcpy(priv, seed, 32);
		memcpy(pub, pk, 32);
		mp_crypto_wipe(pk, sizeof(pk));
		return(TRUE);
	}
#else
	memcpy(priv, seed, 32);
	mp_crypto_x25519(pub, priv, _base);
	return(TRUE);
#endif
}

/**
 * @brief Encapsulate with DHKEM(X25519, HKDF-SHA256)
 * @param[in] pub Recipient public key, 32 bytes
 * @param[in] publen Length of pub, exactly MP_CRYPTO_X25519_PUB
 * @param[in] coins Ephemeral secret, 32 bytes
 * @param[in] coinslen Length of coins
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_X25519_SS
 * @param[out] ct Ephemeral public key, 32 bytes
 * @param[in] ctsize Bytes available at ct, at least MP_CRYPTO_X25519_CT
 * @return 32, or 0
 */
unsigned int mp_crypto_x25519_encaps(const void *pub, unsigned int publen, const void *coins, unsigned int coinslen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize) {
	uint8_t dh[32], ctx[64];
	unsigned int n;

	if(publen != MP_CRYPTO_X25519_PUB || sssize < MP_CRYPTO_X25519_SS || ctsize < MP_CRYPTO_X25519_CT)
		return(0);
	if(!pub || !coins || !ss || !ct || coinslen < 32)
		return(0);
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_mask_rng_t rng;
		uint8_t eph[32];

		if(mp_crypto_mask_start(&rng) != TRUE)
			return(0);
		_ladder(eph, coins, _base, &rng);
		_ladder(dh, coins, pub, &rng);
		mp_crypto_mask_stop(&rng);
		memcpy(ct, eph, 32);
		mp_crypto_wipe(eph, sizeof(eph));
	}
#else
	mp_crypto_x25519(ct, coins, _base);
	mp_crypto_x25519(dh, coins, pub);
#endif
	memcpy(ctx, ct, 32);
	memcpy(ctx + 32, pub, 32);
	n = mp_crypto_dhkem(ss, 32, "SHA256", _suite, dh, 32, ctx, 64);
	mp_crypto_wipe(dh, sizeof(dh));
	mp_crypto_wipe(ctx, sizeof(ctx));
	return(n);
}

/**
 * @brief Decapsulate with DHKEM(X25519, HKDF-SHA256)
 * @param[in] priv Recipient private key, 32 bytes
 * @param[in] privlen Length of priv, exactly MP_CRYPTO_X25519_PRIV
 * @param[in] ct Ephemeral public key
 * @param[in] ctlen Length of ct
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_X25519_SS
 * @return YES when ctlen is 32
 */
mp_bool_t mp_crypto_x25519_decaps(void *priv, unsigned int privlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	uint8_t dh[32], pk[32], ctx[64];
	unsigned int n;

	if(privlen != MP_CRYPTO_X25519_PRIV || sssize < MP_CRYPTO_X25519_SS)
		return(NO);
	if(!priv || !ct || !ss || ctlen != 32)
		return(NO);
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_mask_rng_t rng;

		if(mp_crypto_mask_start(&rng) != TRUE)
			return(NO);
		_ladder(pk, priv, _base, &rng);
		_ladder(dh, priv, ct, &rng);
		mp_crypto_mask_stop(&rng);
	}
#else
	mp_crypto_x25519(pk, priv, _base);
	mp_crypto_x25519(dh, priv, ct);
#endif
	memcpy(ctx, ct, 32);
	memcpy(ctx + 32, pk, 32);
	n = mp_crypto_dhkem(ss, 32, "SHA256", _suite, dh, 32, ctx, 64);
	mp_crypto_wipe(dh, sizeof(dh));
	mp_crypto_wipe(pk, sizeof(pk));
	mp_crypto_wipe(ctx, sizeof(ctx));
	return(n == 32 ? YES : NO);
}

/**
 * @brief Decapsulate with a fuse slot
 * @param[in] fuse Slot of role MP_CRYPTO_FUSE_X25519
 * @param[in] wrapped Blob the arch defines
 * @param[in] wrappedlen Byte length of wrapped
 * @param[in] ct Ciphertext
 * @param[in] ctlen Length of ct
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_X25519_SS
 * @return NO when this series has no X25519 accelerator
 */
mp_bool_t mp_crypto_x25519_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	static mp_bool_t said;

	if(sssize < MP_CRYPTO_X25519_SS)
		return(NO);
	if(!ss || (ctlen && !ct))
		return(NO);
#ifdef MP_ARCH_X25519
	mp_bool_t ok;

#ifdef SUPPORT_COMMON_CRYPTO_FUSE
	if(mp_crypto_fuse_check(fuse, MP_CRYPTO_FUSE_X25519) != YES)
		return(NO);
#endif
	ok = mp_arch_x25519_decaps_fuse(fuse, wrapped, wrappedlen, ct, ctlen, ss);
	if(ok != YES && said == NO) {
		mp_printk("X25519: the accelerator refused the fuse");
		said = YES;
	}
	return(ok);
#else
	(void)fuse;
	(void)wrapped;
	(void)wrappedlen;
	if(said == NO) {
		mp_printk("X25519: this build has no fuse");
		said = YES;
	}
	return(NO);
#endif
}

/**@}*/

#endif
