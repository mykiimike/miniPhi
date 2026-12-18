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

#if defined(SUPPORT_COMMON_CRYPTO_MODE_ISAP) && !defined(_MP_COMMON_CRYPTO_ISAP_C)
#define _MP_COMMON_CRYPTO_ISAP_C

#include "isap.h"
#include "../../permutation/ascon/asconp.h"
#include <crypto/ct.h>
#include <stddef.h>
#include <stdint.h>
#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonIsap ISAP

@ingroup mpCommon

@brief ISAP v2.0 (NIST LWC finalist)

ISAP-A-128a is the primary recommendation. The Ascon-p state is five
big-endian 64-bit words, matching the ISAP specification. Re-keying
absorbs one bit at a time into the most significant bit of the first
state byte. Hashing and encryption use an 8-byte rate. Published values
are the ciphertext and the tag. Plaintext is written only after the tag
matches.

With MP_CRYPTO_SCA the key and the state stay in Boolean shares. Public
bytes enter share 0. A published word is masked down to the bytes the
call returns before the shares are combined. Verification keeps the tag
in shares and opens only the accept bit.

@{
*/

#define _ISAP_A128A 0
#define _ISAP_A128 1
#define _ISAP_STATE 40u
#define _ISAP_KE 24u

typedef struct {
	unsigned int sH;
	unsigned int sB;
	unsigned int sE;
	unsigned int sK;
} _isap_p;

typedef struct {
#ifdef MP_CRYPTO_SCA
	uint64_t s[MP_CRYPTO_ASCON_WORDS][2];
	uint64_t k0[2];
	uint64_t k1[2];
	mp_crypto_mask_rng_t *rng;
#else
	uint64_t s[MP_CRYPTO_ASCON_WORDS];
	uint64_t k0;
	uint64_t k1;
#endif
	_isap_p p;
} _isap_st;

static const _isap_p _isap_a128a = {
	MP_CRYPTO_ISAP_A128A_SH, MP_CRYPTO_ISAP_A128A_SB,
	MP_CRYPTO_ISAP_A128A_SE, MP_CRYPTO_ISAP_A128A_SK
};
static const _isap_p _isap_a128 = {
	MP_CRYPTO_ISAP_A128_SH, MP_CRYPTO_ISAP_A128_SB,
	MP_CRYPTO_ISAP_A128_SE, MP_CRYPTO_ISAP_A128_SK
};

static int _isap_big(uint64_t n) {
#if SIZE_MAX < UINT64_MAX
	return(n > (uint64_t)SIZE_MAX);
#else
	(void)n;
	return(0);
#endif
}

/* ISAP Ascon-p loads and stores bytes most-significant first. */
#ifndef MP_CRYPTO_SCA
static uint64_t _isap_be(const uint8_t *p, unsigned int n) {
	uint64_t w = 0;
	unsigned int i;

	if(n > 8u)
		n = 8u;
	if(!p)
		return(0);
	for(i = 0; i < n; i++)
		w |= (uint64_t)p[i] << (56u - (i << 3));
	return(w);
}
#endif

static void _isap_be_put(uint8_t *p, unsigned int n, uint64_t w) {
	unsigned int i;

	if(!p)
		return;
	if(n > 8u)
		n = 8u;
	for(i = 0; i < n; i++)
		p[i] = (uint8_t)(w >> (56u - (i << 3)));
}

static uint64_t _isap_high(unsigned int n) {
	if(n >= 8u)
		return(~UINT64_C(0));
	if(n == 0u)
		return(0);
	return(~UINT64_C(0) << (64u - (n << 3)));
}

static void _isap_iv(uint8_t iv[8], uint8_t domain, const _isap_p *p) {
	iv[0] = domain;
	iv[1] = 128u;
	iv[2] = 64u;
	iv[3] = 1u;
	iv[4] = (uint8_t)p->sH;
	iv[5] = (uint8_t)p->sB;
	iv[6] = (uint8_t)p->sE;
	iv[7] = (uint8_t)p->sK;
}

static mp_ret_t _isap_perm(_isap_st *st, unsigned int rounds) {
#ifdef MP_CRYPTO_SCA
	_isap_st *p = st;

	/* GCC 14 -O2 otherwise treats st->s as a 16-byte object after inlining. */
	__asm__ volatile("" : "+r"(p));
	return(mp_crypto_ascon_permute_shares(p->rng, p->s, rounds));
#else
	return(mp_crypto_ascon_permute(st->s, rounds));
#endif
}

static void _isap_zero(_isap_st *st) {
	unsigned int i;

	for(i = 0; i < MP_CRYPTO_ASCON_WORDS; i++) {
#ifdef MP_CRYPTO_SCA
		st->s[i][0] = 0;
		st->s[i][1] = 0;
#else
		st->s[i] = 0;
#endif
	}
}

static void _isap_xor_byte(_isap_st *st, unsigned int off, uint8_t b) {
	unsigned int word = off >> 3;
	unsigned int shift = 56u - ((off & 7u) << 3);
	uint64_t v = (uint64_t)b << shift;

#ifdef MP_CRYPTO_SCA
	st->s[word][0] = mp_ct_barrier64(st->s[word][0] ^ v);
#else
	st->s[word] = mp_ct_barrier64(st->s[word] ^ v);
#endif
}

static void _isap_xor_bytes(_isap_st *st, unsigned int off, const uint8_t *p, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		_isap_xor_byte(st, off + i, p[i]);
}

static void _isap_set_bytes(_isap_st *st, unsigned int off, const uint8_t *p, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++) {
		unsigned int at = off + i;
		unsigned int word = at >> 3;
		unsigned int shift = 56u - ((at & 7u) << 3);
		uint64_t keep = ~((uint64_t)0xffu << shift);
		uint64_t v = (uint64_t)p[i] << shift;

#ifdef MP_CRYPTO_SCA
		st->s[word][0] = mp_ct_barrier64((st->s[word][0] & keep) | v);
		st->s[word][1] = mp_ct_barrier64(st->s[word][1] & keep);
#else
		st->s[word] = mp_ct_barrier64((st->s[word] & keep) | v);
#endif
	}
}

#ifdef MP_CRYPTO_SCA
static uint64_t _isap_reveal_sh(mp_crypto_mask_rng_t *rng, const uint64_t sh[2], unsigned int n) {
	uint64_t m;
	uint64_t a;
	uint64_t b;

	if(!n)
		return(0);
	m = _isap_high(n);
	a = mp_ct_barrier64(sh[0] & m);
	mp_crypto_mask_scrub(rng);
	b = mp_ct_barrier64(sh[1] & m);
	a = mp_ct_barrier64(a ^ b);
	mp_crypto_wipe(&b, sizeof(b));
	mp_crypto_wipe(&m, sizeof(m));
	return(a);
}

/* Up to eight secret bytes become two shares, never a clear word. */
static void _isap_split_bytes(mp_crypto_mask_rng_t *rng, uint64_t sh[2], const uint8_t *p, unsigned int n) {
	unsigned int i;

	sh[0] = 0;
	sh[1] = 0;
	for(i = 0; i < n; i++) {
		uint8_t m = (uint8_t)mp_crypto_mask_word(rng);
		uint8_t s0;
		unsigned int shift = 56u - (i << 3);

		sh[1] = mp_ct_barrier64(sh[1] ^ ((uint64_t)m << shift));
		mp_crypto_mask_scrub(rng);
		s0 = (uint8_t)(p[i] ^ m);
		sh[0] = mp_ct_barrier64(sh[0] ^ ((uint64_t)s0 << shift));
		mp_crypto_wipe(&m, sizeof(m));
		mp_crypto_wipe(&s0, sizeof(s0));
	}
}
#endif

static void _isap_extract(_isap_st *st, uint8_t *out, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; ) {
		unsigned int word = i >> 3;
		unsigned int take = n - i;
		uint64_t w;

		if(take > 8u)
			take = 8u;
#ifdef MP_CRYPTO_SCA
		w = _isap_reveal_sh(st->rng, st->s[word], take);
#else
		w = mp_ct_barrier64(st->s[word] & _isap_high(take));
#endif
		_isap_be_put(out + i, take, w);
		mp_crypto_wipe(&w, sizeof(w));
		i += take;
	}
}

static void _isap_load_key(_isap_st *st, const uint8_t *key) {
#ifdef MP_CRYPTO_SCA
	_isap_split_bytes(st->rng, st->k0, key, 8);
	_isap_split_bytes(st->rng, st->k1, key + 8, 8);
#else
	st->k0 = _isap_be(key, 8);
	st->k1 = _isap_be(key + 8, 8);
#endif
}

static mp_ret_t _isap_rk(_isap_st *st, const uint8_t *iv, const uint8_t *in, unsigned int inlen, unsigned int outlen) {
	unsigned int nbits = inlen << 3;
	unsigned int i;
	mp_ret_t ok;

	_isap_zero(st);
#ifdef MP_CRYPTO_SCA
	st->s[0][0] = mp_ct_barrier64(st->k0[0]);
	st->s[1][0] = mp_ct_barrier64(st->k1[0]);
	mp_crypto_mask_scrub(st->rng);
	st->s[0][1] = mp_ct_barrier64(st->k0[1]);
	st->s[1][1] = mp_ct_barrier64(st->k1[1]);
#else
	st->s[0] = st->k0;
	st->s[1] = st->k1;
#endif
	_isap_xor_bytes(st, 16u, iv, 8u);
	ok = _isap_perm(st, st->p.sK);
	if(ok != TRUE)
		return(FALSE);
	for(i = 0; i + 1u < nbits; i++) {
		unsigned int bit = (unsigned int)((in[i >> 3] >> (7u - (i & 7u))) & 1u);

		_isap_xor_byte(st, 0, (uint8_t)(bit << 7));
		if(_isap_perm(st, st->p.sB) != TRUE)
			return(FALSE);
	}
	{
		unsigned int bit = (unsigned int)(in[inlen - 1u] & 1u);

		_isap_xor_byte(st, 0, (uint8_t)(bit << 7));
	}
	if(_isap_perm(st, st->p.sK) != TRUE)
		return(FALSE);
	(void)outlen;
	return(TRUE);
}

static mp_ret_t _isap_absorb_ad(_isap_st *st, const uint8_t *ad, uint64_t adlen) {
	unsigned int rate = MP_CRYPTO_ISAP_RATE;
	uint64_t i;

	for(i = 0; i < adlen; i++) {
		if(rate == 0u) {
			if(_isap_perm(st, st->p.sH) != TRUE)
				return(FALSE);
			rate = MP_CRYPTO_ISAP_RATE;
		}
		_isap_xor_byte(st, MP_CRYPTO_ISAP_RATE - rate, ad[i]);
		rate--;
	}
	if(rate == 0u) {
		if(_isap_perm(st, st->p.sH) != TRUE)
			return(FALSE);
		rate = MP_CRYPTO_ISAP_RATE;
	}
	_isap_xor_byte(st, MP_CRYPTO_ISAP_RATE - rate, 0x80u);
	return(_isap_perm(st, st->p.sH));
}

static mp_ret_t _isap_absorb_ct(_isap_st *st, const uint8_t *ct, uint64_t ctlen) {
	unsigned int rate = MP_CRYPTO_ISAP_RATE;
	uint64_t i;

	for(i = 0; i < ctlen; i++) {
		_isap_xor_byte(st, MP_CRYPTO_ISAP_RATE - rate, ct[i]);
		rate--;
		if(rate == 0u) {
			if(_isap_perm(st, st->p.sH) != TRUE)
				return(FALSE);
			rate = MP_CRYPTO_ISAP_RATE;
		}
	}
	_isap_xor_byte(st, MP_CRYPTO_ISAP_RATE - rate, 0x80u);
	return(_isap_perm(st, st->p.sH));
}

#ifdef MP_CRYPTO_SCA
static void _isap_copy_shares(_isap_st *st, uint64_t dst[][2], unsigned int words) {
	unsigned int i;

	for(i = 0; i < words; i++) {
		dst[i][0] = mp_ct_barrier64(st->s[i][0]);
		mp_crypto_mask_scrub(st->rng);
		dst[i][1] = mp_ct_barrier64(st->s[i][1]);
	}
}

static void _isap_set_shares(_isap_st *st, const uint64_t src[][2], unsigned int words) {
	unsigned int i;

	for(i = 0; i < words; i++) {
		st->s[i][0] = mp_ct_barrier64(src[i][0]);
		mp_crypto_mask_scrub(st->rng);
		st->s[i][1] = mp_ct_barrier64(src[i][1]);
	}
}
#endif

static mp_ret_t _isap_mac(_isap_st *st, const uint8_t *nonce, const uint8_t *ad, uint64_t adlen, const uint8_t *ct, uint64_t ctlen, uint8_t *tag, uint32_t *diff, const uint8_t *tag_in) {
	uint8_t iv[8];
	uint8_t y[MP_CRYPTO_ISAP_KEY];
#ifdef MP_CRYPTO_SCA
	uint64_t saved[MP_CRYPTO_ASCON_WORDS][2];
	uint64_t ka[2][2];
	uint64_t t0[2];
	uint64_t t1[2];
#else
	uint64_t saved[MP_CRYPTO_ASCON_WORDS];
	uint8_t ka[MP_CRYPTO_ISAP_KEY];
	uint8_t full[MP_CRYPTO_ISAP_TAG];
#endif
	unsigned int w;
	mp_ret_t ok = FALSE;

	_isap_zero(st);
	_isap_xor_bytes(st, 0, nonce, MP_CRYPTO_ISAP_NONCE);
	_isap_iv(iv, 0x01u, &st->p);
	_isap_xor_bytes(st, 16u, iv, 8u);
	if(_isap_perm(st, st->p.sH) != TRUE)
		goto done;
	if(_isap_absorb_ad(st, ad, adlen) != TRUE)
		goto done;
	_isap_xor_byte(st, _ISAP_STATE - 1u, 0x01u);
	if(_isap_absorb_ct(st, ct, ctlen) != TRUE)
		goto done;
	_isap_extract(st, y, MP_CRYPTO_ISAP_KEY);
	for(w = 0; w < MP_CRYPTO_ASCON_WORDS; w++) {
#ifdef MP_CRYPTO_SCA
		saved[w][0] = st->s[w][0];
		saved[w][1] = st->s[w][1];
#else
		saved[w] = st->s[w];
#endif
	}
	_isap_iv(iv, 0x02u, &st->p);
	if(_isap_rk(st, iv, y, MP_CRYPTO_ISAP_KEY, MP_CRYPTO_ISAP_KEY) != TRUE)
		goto done;
#ifdef MP_CRYPTO_SCA
	_isap_copy_shares(st, ka, 2u);
#else
	_isap_extract(st, ka, MP_CRYPTO_ISAP_KEY);
#endif
	for(w = 0; w < MP_CRYPTO_ASCON_WORDS; w++) {
#ifdef MP_CRYPTO_SCA
		st->s[w][0] = saved[w][0];
		st->s[w][1] = saved[w][1];
#else
		st->s[w] = saved[w];
#endif
	}
#ifdef MP_CRYPTO_SCA
	_isap_set_shares(st, ka, 2u);
#else
	_isap_set_bytes(st, 0, ka, MP_CRYPTO_ISAP_KEY);
#endif
	if(_isap_perm(st, st->p.sH) != TRUE)
		goto done;
	if(tag) {
		_isap_extract(st, tag, MP_CRYPTO_ISAP_TAG);
		ok = TRUE;
		goto done;
	}
#ifdef MP_CRYPTO_SCA
	t0[0] = mp_ct_barrier64(st->s[0][0]);
	t1[0] = mp_ct_barrier64(st->s[1][0]);
	mp_crypto_mask_scrub(st->rng);
	t0[1] = mp_ct_barrier64(st->s[0][1]);
	t1[1] = mp_ct_barrier64(st->s[1][1]);
	{
		uint32_t acc[2];
		uint32_t part[2];
		unsigned int i;
		unsigned int filled = 0;
		uint32_t bit;

		acc[0] = 0;
		acc[1] = 0;
		part[0] = 0;
		part[1] = 0;
		for(i = 0; i < MP_CRYPTO_ISAP_TAG; i++) {
			const uint64_t *w = i < 8u ? t0 : t1;
			unsigned int boff = i < 8u ? i : i - 8u;
			unsigned int shift = 56u - (boff << 3);
			uint32_t b0 = (uint32_t)((w[0] >> shift) & 0xffu);
			uint32_t b1;

			mp_crypto_mask_scrub(st->rng);
			b1 = (uint32_t)((w[1] >> shift) & 0xffu);
			b0 ^= tag_in[i];
			part[0] = mp_ct_barrier(part[0] ^ (b0 << (filled << 3)));
			mp_crypto_mask_scrub(st->rng);
			part[1] = mp_ct_barrier(part[1] ^ (b1 << (filled << 3)));
			filled++;
			if(filled == 4u) {
				mp_crypto_mask_or(st->rng, acc, acc, part);
				part[0] = 0;
				part[1] = 0;
				filled = 0;
			}
			mp_crypto_wipe(&b0, sizeof(b0));
			mp_crypto_wipe(&b1, sizeof(b1));
		}
		bit = mp_crypto_mask_is_zero(st->rng, acc) ^ 1u;
		*diff = bit;
		mp_crypto_wipe(acc, sizeof(acc));
		mp_crypto_wipe(part, sizeof(part));
	}
	mp_crypto_wipe(t0, sizeof(t0));
	mp_crypto_wipe(t1, sizeof(t1));
#else
	_isap_extract(st, full, MP_CRYPTO_ISAP_TAG);
	*diff = mp_ct_memneq(full, tag_in, MP_CRYPTO_ISAP_TAG);
	mp_crypto_wipe(full, sizeof(full));
#endif
	ok = TRUE;
done:
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(ka, sizeof(ka));
	mp_crypto_wipe(saved, sizeof(saved));
	mp_crypto_wipe(iv, sizeof(iv));
	return(ok);
}

static mp_ret_t _isap_crypt(_isap_st *st, const uint8_t *nonce, const uint8_t *in, uint8_t *out, uint64_t len, int open, uint64_t *written) {
	uint8_t iv[8];
	unsigned int rate = 0;
	uint64_t i;
	mp_ret_t ok = FALSE;

	*written = 0;
#ifndef MP_CRYPTO_SCA
	(void)open;
#endif
	if(!len)
		return(TRUE);
	_isap_iv(iv, 0x03u, &st->p);
	if(_isap_rk(st, iv, nonce, MP_CRYPTO_ISAP_NONCE, _ISAP_KE) != TRUE)
		goto done;
	_isap_set_bytes(st, _ISAP_KE, nonce, MP_CRYPTO_ISAP_NONCE);
	for(i = 0; i < len; i++) {
		unsigned int off;
		unsigned int word;
		unsigned int shift;
#ifndef MP_CRYPTO_SCA
		uint8_t ks;
#endif
		uint8_t outb;

		if(rate == 0u) {
			if(_isap_perm(st, st->p.sE) != TRUE)
				goto done;
			rate = MP_CRYPTO_ISAP_RATE;
		}
		off = (unsigned int)(i & 7u);
		word = 0;
		shift = 56u - (off << 3);
#ifdef MP_CRYPTO_SCA
		{
			uint8_t k0 = (uint8_t)((st->s[word][0] >> shift) & 0xffu);
			uint8_t k1;
			uint8_t p0;
			uint8_t p1;
			uint8_t m;
			uint8_t c0;
			uint8_t c1;

			mp_crypto_mask_scrub(st->rng);
			k1 = (uint8_t)((st->s[word][1] >> shift) & 0xffu);
			if(open) {
				p0 = (uint8_t)(k0 ^ in[i]);
				p1 = k1;
				c0 = (uint8_t)mp_ct_barrier(p0);
				mp_crypto_mask_scrub(st->rng);
				c1 = (uint8_t)mp_ct_barrier(p1);
				outb = (uint8_t)(c0 ^ c1);
			} else {
				m = (uint8_t)mp_crypto_mask_word(st->rng);
				p1 = m;
				mp_crypto_mask_scrub(st->rng);
				p0 = (uint8_t)(in[i] ^ m);
				c0 = (uint8_t)(k0 ^ p0);
				mp_crypto_mask_scrub(st->rng);
				c1 = (uint8_t)(k1 ^ p1);
				outb = (uint8_t)(c0 ^ c1);
				mp_ct_public_mem(&outb, 1);
				mp_crypto_wipe(&m, sizeof(m));
			}
			mp_crypto_wipe(&k0, sizeof(k0));
			mp_crypto_wipe(&k1, sizeof(k1));
			mp_crypto_wipe(&p0, sizeof(p0));
			mp_crypto_wipe(&p1, sizeof(p1));
			mp_crypto_wipe(&c0, sizeof(c0));
			mp_crypto_wipe(&c1, sizeof(c1));
		}
#else
		ks = (uint8_t)((st->s[word] >> shift) & 0xffu);
		outb = (uint8_t)(in[i] ^ ks);
		mp_crypto_wipe(&ks, sizeof(ks));
#endif
		out[i] = outb;
		*written += 1u;
		rate--;
		mp_crypto_wipe(&outb, sizeof(outb));
	}
	ok = TRUE;
done:
	mp_crypto_wipe(iv, sizeof(iv));
	return(ok);
}

static int _isap_span(const void *a, uint64_t an, const void *b, uint64_t bn, int same_ok) {
	uintptr_t aa;
	uintptr_t bb;
	uintptr_t ae;
	uintptr_t be;

	if(!an || !bn || !a || !b)
		return(0);
	if(_isap_big(an) || _isap_big(bn))
		return(1);
	aa = (uintptr_t)a;
	bb = (uintptr_t)b;
	if(aa > UINTPTR_MAX - (uintptr_t)an || bb > UINTPTR_MAX - (uintptr_t)bn)
		return(1);
	if(aa == bb)
		return(same_ok ? 0 : 1);
	ae = aa + (uintptr_t)an;
	be = bb + (uintptr_t)bn;
	if(aa < be && bb < ae)
		return(1);
	return(0);
}

static int _isap_hits_inputs(const void *out, uint64_t len, const void *key, unsigned int keylen, const void *nonce, unsigned int noncelen, const void *aad, uint64_t aadlen) {
	return(_isap_span(out, len, key, keylen, 0) ||
		_isap_span(out, len, nonce, noncelen, 0) ||
		_isap_span(out, len, aad, aadlen, 0));
}

static int _isap_args(const void *key, unsigned int keylen, const void *nonce, unsigned int noncelen, const void *aad, uint64_t aadlen, const void *in, uint64_t len, void *out, const void *tag, unsigned int taglen) {
	if(!key || keylen != MP_CRYPTO_ISAP_KEY || !nonce || noncelen != MP_CRYPTO_ISAP_NONCE)
		return(0);
	if(!tag || taglen != MP_CRYPTO_ISAP_TAG)
		return(0);
	if(_isap_big(aadlen) || _isap_big(len))
		return(0);
	if(aadlen && !aad)
		return(0);
	if(len && (!in || !out))
		return(0);
	if(_isap_span(in, len, out, len, 1))
		return(0);
	if(_isap_hits_inputs(out, len, key, keylen, nonce, noncelen, aad, aadlen))
		return(0);
	if(_isap_span(tag, taglen, out, len, 0) || _isap_span(tag, taglen, in, len, 0))
		return(0);
	return(1);
}

static void _isap_drop(void *p, uint64_t n) {
	if(n && p && !_isap_big(n))
		mp_crypto_wipe(p, (size_t)n);
}

static mp_ret_t _isap_encrypt(int variant, const void *key, unsigned int keylen, const void *nonce, unsigned int noncelen, const void *aad, uint64_t aadlen, const void *pt, uint64_t ptlen, uint8_t *ct, uint8_t *tag, unsigned int taglen) {
	_isap_st st;
	uint64_t written = 0;
	mp_ret_t ok = FALSE;
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t rng;
#endif

	if(!_isap_args(key, keylen, nonce, noncelen, aad, aadlen, pt, ptlen, ct, tag, taglen))
		return(FALSE);
	if(_isap_hits_inputs(tag, taglen, key, keylen, nonce, noncelen, aad, aadlen))
		return(FALSE);
	mp_crypto_wipe(&st, sizeof(st));
	st.p = variant == _ISAP_A128 ? _isap_a128 : _isap_a128a;
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	st.rng = &rng;
#endif
	_isap_load_key(&st, key);
	if(ptlen) {
		if(_isap_crypt(&st, nonce, pt, ct, ptlen, 0, &written) != TRUE)
			goto done;
	}
	if(_isap_mac(&st, nonce, aad, aadlen, ptlen ? ct : NULL, ptlen, tag, NULL, NULL) != TRUE)
		goto done;
	ok = TRUE;
done:
	mp_crypto_wipe(&st, sizeof(st));
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_stop(&rng);
#endif
	if(ok == TRUE) {
		if(ptlen)
			mp_ct_public_mem(ct, (size_t)ptlen);
		mp_ct_public_mem(tag, taglen);
	} else
		_isap_drop(ct, written);
	return(ok);
}

static mp_ret_t _isap_decrypt(int variant, const void *key, unsigned int keylen, const void *nonce, unsigned int noncelen, const void *aad, uint64_t aadlen, const void *ct, uint64_t ctlen, const void *tag, unsigned int taglen, uint8_t *pt) {
	_isap_st st;
	uint64_t written = 0;
	uint32_t diff = 1u;
	mp_ret_t ok = FALSE;
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t rng;
#endif

	if(!_isap_args(key, keylen, nonce, noncelen, aad, aadlen, ct, ctlen, pt, tag, taglen))
		return(FALSE);
	mp_crypto_wipe(&st, sizeof(st));
	st.p = variant == _ISAP_A128 ? _isap_a128 : _isap_a128a;
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	st.rng = &rng;
#endif
	_isap_load_key(&st, key);
	if(_isap_mac(&st, nonce, aad, aadlen, ctlen ? ct : NULL, ctlen, NULL, &diff, tag) != TRUE)
		goto done;
	ok = TRUE;
done:
	mp_crypto_wipe(&st, sizeof(st));
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_stop(&rng);
#endif
	if(ok != TRUE)
		return(FALSE);
	if(mp_ct_public(diff))
		return(FALSE);
	if(!ctlen)
		return(TRUE);
	mp_crypto_wipe(&st, sizeof(st));
	st.p = variant == _ISAP_A128 ? _isap_a128 : _isap_a128a;
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	st.rng = &rng;
#endif
	_isap_load_key(&st, key);
	ok = _isap_crypt(&st, nonce, ct, pt, ctlen, 1, &written);
	mp_crypto_wipe(&st, sizeof(st));
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_stop(&rng);
#endif
	if(ok != TRUE) {
		_isap_drop(pt, written);
		return(FALSE);
	}
	return(TRUE);
}

mp_ret_t mp_crypto_isap_aead_encrypt(const void *key, unsigned int keylen, const void *nonce, unsigned int noncelen, const void *aad, uint64_t aadlen, const void *pt, uint64_t ptlen, uint8_t *ct, uint8_t *tag, unsigned int taglen) {
	return(_isap_encrypt(_ISAP_A128A, key, keylen, nonce, noncelen, aad, aadlen, pt, ptlen, ct, tag, taglen));
}

mp_ret_t mp_crypto_isap_aead_decrypt(const void *key, unsigned int keylen, const void *nonce, unsigned int noncelen, const void *aad, uint64_t aadlen, const void *ct, uint64_t ctlen, const void *tag, unsigned int taglen, uint8_t *pt) {
	return(_isap_decrypt(_ISAP_A128A, key, keylen, nonce, noncelen, aad, aadlen, ct, ctlen, tag, taglen, pt));
}

mp_ret_t mp_crypto_isap_a128_encrypt(const void *key, unsigned int keylen, const void *nonce, unsigned int noncelen, const void *aad, uint64_t aadlen, const void *pt, uint64_t ptlen, uint8_t *ct, uint8_t *tag, unsigned int taglen) {
	return(_isap_encrypt(_ISAP_A128, key, keylen, nonce, noncelen, aad, aadlen, pt, ptlen, ct, tag, taglen));
}

mp_ret_t mp_crypto_isap_a128_decrypt(const void *key, unsigned int keylen, const void *nonce, unsigned int noncelen, const void *aad, uint64_t aadlen, const void *ct, uint64_t ctlen, const void *tag, unsigned int taglen, uint8_t *pt) {
	return(_isap_decrypt(_ISAP_A128, key, keylen, nonce, noncelen, aad, aadlen, ct, ctlen, tag, taglen, pt));
}

/** @} */

#endif
