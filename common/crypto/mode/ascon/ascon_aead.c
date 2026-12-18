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

#if defined(SUPPORT_COMMON_CRYPTO_MODE_ASCON) && !defined(_MP_COMMON_CRYPTO_ASCON_AEAD_C)
#define _MP_COMMON_CRYPTO_ASCON_AEAD_C

#include "ascon_aead.h"
#include "../../permutation/ascon/asconp.h"
#include <crypto/ct.h>
#include <stddef.h>
#include <stdint.h>
#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonAsconAead Ascon-AEAD128

@ingroup mpCommon

@brief Ascon-AEAD128 (NIST SP 800-232 section 4)

Parameter set: 16-byte key, 16-byte nonce, rate 16, IV 0x00001000808c0001,
Ascon-p[12] then Ascon-p[8], little-endian. The tag is the last 128 bits of
the final state xored with the key. A call may keep the leftmost 4 to 16
bytes. A 32-byte key is not nonce masking.

Published values are the ciphertext and the requested tag bytes. Plaintext
is written only after the tag matches. With MP_CRYPTO_SCA the key and the
nonce-mask key are split a byte at a time, and the 320-bit state stays in
Boolean shares. The permutation is mp_crypto_ascon_permute_shares. Public
bytes (nonce, associated data, plaintext, the pad bit, the domain bit) enter
share 0. A published word is masked down to the bytes the call returns
before the shares are combined: a partial ciphertext, a partial plaintext,
and a truncated tag do not open the leftover bytes or the pad bit.
Decryption's first pass keeps the tag in shares, compares the requested
prefix with masked ORs, and opens only the accept bit. The second pass
xors ciphertext into the rate shares and only then opens plaintext.

@{
*/

#define _AEAD_ENC 0
#define _AEAD_DEC 1
#define _AEAD_OPEN 2
#define _AEAD_DSEP UINT64_C(0x8000000000000000)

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
} _aead_st;

static int _aead_big(uint64_t n) {
#if SIZE_MAX < UINT64_MAX
	return(n > (uint64_t)SIZE_MAX);
#else
	(void)n;
	return(0);
#endif
}

static mp_ret_t _aead_perm(_aead_st *st, unsigned int rounds) {
#ifdef MP_CRYPTO_SCA
	return(mp_crypto_ascon_permute_shares(st->rng, st->s, rounds));
#else
	return(mp_crypto_ascon_permute(st->s, rounds));
#endif
}

static void _aead_xor(_aead_st *st, unsigned int word, uint64_t v) {
#ifdef MP_CRYPTO_SCA
	st->s[word][0] = mp_ct_barrier64(st->s[word][0] ^ v);
#else
	st->s[word] = mp_ct_barrier64(st->s[word] ^ v);
#endif
}

static void _aead_xor_key(_aead_st *st, unsigned int word, int which) {
#ifdef MP_CRYPTO_SCA
	uint64_t *k = which ? st->k1 : st->k0;

	st->s[word][0] = mp_ct_barrier64(st->s[word][0] ^ k[0]);
	mp_crypto_mask_scrub(st->rng);
	st->s[word][1] = mp_ct_barrier64(st->s[word][1] ^ k[1]);
#else
	st->s[word] = mp_ct_barrier64(st->s[word] ^ (which ? st->k1 : st->k0));
#endif
}

static void _aead_set_rate(_aead_st *st, uint64_t c0, uint64_t c1) {
#ifdef MP_CRYPTO_SCA
	st->s[0][0] = mp_ct_barrier64(c0);
	st->s[0][1] = 0;
	st->s[1][0] = mp_ct_barrier64(c1);
	st->s[1][1] = 0;
#else
	st->s[0] = mp_ct_barrier64(c0);
	st->s[1] = mp_ct_barrier64(c1);
#endif
}

static uint64_t _aead_low(unsigned int n) {
	if(n >= 8u)
		return(~UINT64_C(0));
	if(n == 0u)
		return(0);
	return((UINT64_C(1) << (n << 3)) - UINT64_C(1));
}

#ifdef MP_CRYPTO_SCA
/* Combine shares only after the unpublished bytes are cleared. n is 0..8. */
static uint64_t _aead_reveal_sh(mp_crypto_mask_rng_t *rng, const uint64_t sh[2], unsigned int n) {
	uint64_t m;
	uint64_t a;
	uint64_t b;

	if(!n)
		return(0);
	m = _aead_low(n);
	a = mp_ct_barrier64(sh[0] & m);
	mp_crypto_mask_scrub(rng);
	b = mp_ct_barrier64(sh[1] & m);
	a = mp_ct_barrier64(a ^ b);
	mp_crypto_wipe(&b, sizeof(b));
	mp_crypto_wipe(&m, sizeof(m));
	return(a);
}
#endif

static uint64_t _aead_reveal(_aead_st *st, unsigned int word, unsigned int n) {
#ifdef MP_CRYPTO_SCA
	return(_aead_reveal_sh(st->rng, st->s[word], n));
#else
	return(mp_ct_barrier64(st->s[word] & _aead_low(n)));
#endif
}

/* Plaintext publication: ciphertext is xored into share 0, then only n0 and n1 bytes are opened. The state rate is left as the keystream. */
static void _aead_publish(_aead_st *st, uint64_t c0, uint64_t c1, unsigned int n0, unsigned int n1, uint64_t *w0, uint64_t *w1) {
#ifdef MP_CRYPTO_SCA
	uint64_t r0[2];
	uint64_t r1[2];

	r0[0] = mp_ct_barrier64(st->s[0][0] ^ c0);
	r1[0] = n1 ? mp_ct_barrier64(st->s[1][0] ^ c1) : 0;
	mp_crypto_mask_scrub(st->rng);
	r0[1] = mp_ct_barrier64(st->s[0][1]);
	r1[1] = n1 ? mp_ct_barrier64(st->s[1][1]) : 0;
	*w0 = _aead_reveal_sh(st->rng, r0, n0);
	*w1 = _aead_reveal_sh(st->rng, r1, n1);
	mp_crypto_wipe(r0, sizeof(r0));
	mp_crypto_wipe(r1, sizeof(r1));
#else
	*w0 = mp_ct_barrier64((st->s[0] ^ c0) & _aead_low(n0));
	*w1 = mp_ct_barrier64((st->s[1] ^ c1) & _aead_low(n1));
#endif
}

static uint64_t _aead_mix(uint64_t old, uint64_t c, unsigned int n, int pad, unsigned int at) {
	uint64_t m = _aead_low(n);
	uint64_t d = 0;
	uint64_t out;

	if(pad)
		d = UINT64_C(1) << (at << 3);
	out = (c & m) | ((old ^ d) & ~m);
	mp_crypto_wipe(&d, sizeof(d));
	return(mp_ct_barrier64(out));
}

static void _aead_merge(_aead_st *st, uint64_t c0, uint64_t c1, unsigned int n) {
	unsigned int b0 = n < 8u ? n : 8u;
	unsigned int b1 = n > 8u ? n - 8u : 0u;
	int pad0 = n < 8u;
	int pad1 = n >= 8u;
	unsigned int at0 = n < 8u ? n : 0u;
	unsigned int at1 = n >= 8u ? n - 8u : 0u;

#ifdef MP_CRYPTO_SCA
	uint64_t n0 = _aead_mix(st->s[0][0], c0, b0, pad0, at0);
	uint64_t n1 = _aead_mix(st->s[1][0], c1, b1, pad1, at1);
	uint64_t m0 = _aead_mix(st->s[0][1], 0, b0, 0, 0);
	uint64_t m1 = _aead_mix(st->s[1][1], 0, b1, 0, 0);

	st->s[0][0] = n0;
	st->s[1][0] = n1;
	st->s[0][1] = m0;
	st->s[1][1] = m1;
	mp_crypto_wipe(&n0, sizeof(n0));
	mp_crypto_wipe(&n1, sizeof(n1));
	mp_crypto_wipe(&m0, sizeof(m0));
	mp_crypto_wipe(&m1, sizeof(m1));
#else
	st->s[0] = _aead_mix(st->s[0], c0, b0, pad0, at0);
	st->s[1] = _aead_mix(st->s[1], c1, b1, pad1, at1);
#endif
}

static void _aead_load(const uint8_t *p, unsigned int n, uint64_t *w0, uint64_t *w1) {
	unsigned int b0 = n < 8u ? n : 8u;
	unsigned int b1 = n > 8u ? n - 8u : 0u;

	*w0 = 0;
	*w1 = 0;
	if(b0 && p)
		*w0 = mp_crypto_ascon_le(p, b0);
	if(b1 && p)
		*w1 = mp_crypto_ascon_le(p + 8, b1);
}

static void _aead_put(uint8_t *p, unsigned int n, uint64_t w0, uint64_t w1) {
	if(!p || !n)
		return;
	if(n <= 8u)
		mp_crypto_ascon_le_put(p, n, w0);
	else {
		mp_crypto_ascon_le_put(p, 8, w0);
		mp_crypto_ascon_le_put(p + 8, n - 8u, w1);
	}
}

static void _aead_xor_pad(_aead_st *st, const uint8_t *p, unsigned int n) {
	unsigned int b0 = n < 8u ? n : 8u;
	unsigned int b1 = n > 8u ? n - 8u : 0u;
	uint64_t d0 = 0;
	uint64_t d1 = 0;

	if(b0)
		d0 = mp_crypto_ascon_le(p, b0);
	if(b1)
		d1 = mp_crypto_ascon_le(p + 8, b1);
	if(n < 8u)
		d0 ^= UINT64_C(1) << (n << 3);
	else
		d1 ^= UINT64_C(1) << ((n - 8u) << 3);
	_aead_xor(st, 0, d0);
	_aead_xor(st, 1, d1);
	mp_crypto_wipe(&d0, sizeof(d0));
	mp_crypto_wipe(&d1, sizeof(d1));
}

#ifdef MP_CRYPTO_SCA

/* Up to eight secret bytes become two shares, never a clear word. */
static void _aead_split_bytes(mp_crypto_mask_rng_t *rng, uint64_t sh[2], const uint8_t *p, unsigned int n) {
	unsigned int i;

	sh[0] = 0;
	sh[1] = 0;
	for(i = 0; i < n; i++) {
		uint8_t m = (uint8_t)mp_crypto_mask_word(rng);
		uint8_t s0;
		unsigned int shift = i << 3;

		sh[1] = mp_ct_barrier64(sh[1] ^ ((uint64_t)m << shift));
		mp_crypto_mask_scrub(rng);
		s0 = (uint8_t)(p[i] ^ m);
		sh[0] = mp_ct_barrier64(sh[0] ^ ((uint64_t)s0 << shift));
		mp_crypto_wipe(&m, sizeof(m));
		mp_crypto_wipe(&s0, sizeof(s0));
	}
}

static void _aead_refresh(_aead_st *st) {
	mp_crypto_mask_refresh64(st->rng, st->k0);
	mp_crypto_mask_refresh64(st->rng, st->k1);
}

#endif

static void _aead_absorb_plain(_aead_st *st, const uint8_t *p, unsigned int n, int pad) {
#ifdef MP_CRYPTO_SCA
	unsigned int w;
	unsigned int end = n;

	for(w = 0; w < 2u && n; w++) {
		uint64_t sh[2];
		unsigned int take = n < 8u ? n : 8u;

		_aead_split_bytes(st->rng, sh, p, take);
		st->s[w][0] = mp_ct_barrier64(st->s[w][0] ^ sh[0]);
		mp_crypto_mask_scrub(st->rng);
		st->s[w][1] = mp_ct_barrier64(st->s[w][1] ^ sh[1]);
		mp_crypto_wipe(sh, sizeof(sh));
		p += take;
		n -= take;
	}
	if(pad)
		_aead_xor(st, end >> 3, UINT64_C(1) << ((end & 7u) << 3));
#else
	if(pad) {
		_aead_xor_pad(st, p, n);
		return;
	}
	_aead_xor(st, 0, mp_crypto_ascon_le(p, 8));
	_aead_xor(st, 1, mp_crypto_ascon_le(p + 8, 8));
#endif
}

static mp_ret_t _aead_init(_aead_st *st, const uint8_t *key, const uint8_t *nmask, const uint8_t *nonce) {
	mp_ret_t ok;

#ifdef MP_CRYPTO_SCA
	_aead_split_bytes(st->rng, st->k0, key, 8);
	_aead_split_bytes(st->rng, st->k1, key + 8, 8);
	st->s[0][0] = MP_CRYPTO_ASCON_AEAD128_IV;
	st->s[0][1] = 0;
	st->s[1][0] = mp_ct_barrier64(st->k0[0]);
	st->s[2][0] = mp_ct_barrier64(st->k1[0]);
	mp_crypto_mask_scrub(st->rng);
	st->s[1][1] = mp_ct_barrier64(st->k0[1]);
	st->s[2][1] = mp_ct_barrier64(st->k1[1]);
	if(nmask) {
		uint64_t n0 = mp_crypto_ascon_le(nonce, 8);
		uint64_t n1 = mp_crypto_ascon_le(nonce + 8, 8);
		uint64_t a[2];
		uint64_t b[2];

		_aead_split_bytes(st->rng, a, nmask, 8);
		_aead_split_bytes(st->rng, b, nmask + 8, 8);
		a[0] = mp_ct_barrier64(a[0] ^ n0);
		b[0] = mp_ct_barrier64(b[0] ^ n1);
		st->s[3][0] = a[0];
		st->s[3][1] = a[1];
		st->s[4][0] = b[0];
		st->s[4][1] = b[1];
		mp_crypto_wipe(a, sizeof(a));
		mp_crypto_wipe(b, sizeof(b));
		mp_crypto_wipe(&n0, sizeof(n0));
		mp_crypto_wipe(&n1, sizeof(n1));
	} else {
		st->s[3][0] = mp_crypto_ascon_le(nonce, 8);
		st->s[3][1] = 0;
		st->s[4][0] = mp_crypto_ascon_le(nonce + 8, 8);
		st->s[4][1] = 0;
	}
#else
	uint64_t k0 = mp_crypto_ascon_le(key, 8);
	uint64_t k1 = mp_crypto_ascon_le(key + 8, 8);
	uint64_t n0 = mp_crypto_ascon_le(nonce, 8);
	uint64_t n1 = mp_crypto_ascon_le(nonce + 8, 8);

	st->k0 = k0;
	st->k1 = k1;
	st->s[0] = MP_CRYPTO_ASCON_AEAD128_IV;
	st->s[1] = k0;
	st->s[2] = k1;
	if(nmask) {
		n0 ^= mp_crypto_ascon_le(nmask, 8);
		n1 ^= mp_crypto_ascon_le(nmask + 8, 8);
	}
	st->s[3] = n0;
	st->s[4] = n1;
	mp_crypto_wipe(&k0, sizeof(k0));
	mp_crypto_wipe(&k1, sizeof(k1));
	mp_crypto_wipe(&n0, sizeof(n0));
	mp_crypto_wipe(&n1, sizeof(n1));
#endif
	ok = _aead_perm(st, MP_CRYPTO_ASCON_AEAD128_PA);
	if(ok != TRUE)
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	_aead_refresh(st);
#endif
	_aead_xor_key(st, 3, 0);
	_aead_xor_key(st, 4, 1);
	return(TRUE);
}

static mp_ret_t _aead_ad(_aead_st *st, const uint8_t *ad, uint64_t adlen) {
	int any = adlen != 0;

	while(adlen >= 16u) {
		_aead_xor(st, 0, mp_crypto_ascon_le(ad, 8));
		_aead_xor(st, 1, mp_crypto_ascon_le(ad + 8, 8));
		if(_aead_perm(st, MP_CRYPTO_ASCON_AEAD128_PB) != TRUE)
			return(FALSE);
		ad += 16;
		adlen -= 16u;
	}
	if(any) {
		_aead_xor_pad(st, adlen ? ad : NULL, (unsigned int)adlen);
		if(_aead_perm(st, MP_CRYPTO_ASCON_AEAD128_PB) != TRUE)
			return(FALSE);
	}
	_aead_xor(st, 4, _AEAD_DSEP);
	return(TRUE);
}

static mp_ret_t _aead_crypt(_aead_st *st, const uint8_t *in, uint8_t *out, uint64_t len, int mode, uint64_t *written) {
	*written = 0;
	while(len >= 16u) {
		if(mode == _AEAD_ENC) {
			uint64_t w0;
			uint64_t w1;

			_aead_absorb_plain(st, in, 16, 0);
			w0 = _aead_reveal(st, 0, 8);
			w1 = _aead_reveal(st, 1, 8);
			if(out) {
				mp_crypto_ascon_le_put(out, 8, w0);
				mp_crypto_ascon_le_put(out + 8, 8, w1);
				*written += 16u;
			}
			mp_crypto_wipe(&w0, sizeof(w0));
			mp_crypto_wipe(&w1, sizeof(w1));
		} else {
			uint64_t c0 = mp_crypto_ascon_le(in, 8);
			uint64_t c1 = mp_crypto_ascon_le(in + 8, 8);

			if(mode == _AEAD_OPEN && out) {
				uint64_t w0;
				uint64_t w1;

				_aead_publish(st, c0, c1, 8, 8, &w0, &w1);
				mp_crypto_ascon_le_put(out, 8, w0);
				mp_crypto_ascon_le_put(out + 8, 8, w1);
				*written += 16u;
				mp_crypto_wipe(&w0, sizeof(w0));
				mp_crypto_wipe(&w1, sizeof(w1));
			}
			_aead_set_rate(st, c0, c1);
			mp_crypto_wipe(&c0, sizeof(c0));
			mp_crypto_wipe(&c1, sizeof(c1));
		}
		if(_aead_perm(st, MP_CRYPTO_ASCON_AEAD128_PB) != TRUE)
			return(FALSE);
		in += 16;
		if(out)
			out += 16;
		len -= 16u;
	}
	{
		unsigned int n = (unsigned int)len;
		uint64_t c0 = 0;
		uint64_t c1 = 0;

		if(mode == _AEAD_ENC) {
			unsigned int n0 = n < 8u ? n : 8u;
			unsigned int n1 = n > 8u ? n - 8u : 0u;

			_aead_absorb_plain(st, in, n, 1);
			if(n && out) {
				uint64_t w0 = _aead_reveal(st, 0, n0);
				uint64_t w1 = _aead_reveal(st, 1, n1);

				_aead_put(out, n, w0, w1);
				*written += n;
				mp_crypto_wipe(&w0, sizeof(w0));
				mp_crypto_wipe(&w1, sizeof(w1));
			}
		} else {
			unsigned int n0 = n < 8u ? n : 8u;
			unsigned int n1 = n > 8u ? n - 8u : 0u;

			if(n)
				_aead_load(in, n, &c0, &c1);
			if(mode == _AEAD_OPEN && n && out) {
				uint64_t w0;
				uint64_t w1;

				_aead_publish(st, c0, c1, n0, n1, &w0, &w1);
				_aead_put(out, n, w0, w1);
				*written += n;
				mp_crypto_wipe(&w0, sizeof(w0));
				mp_crypto_wipe(&w1, sizeof(w1));
			}
			_aead_merge(st, c0, c1, n);
		}
		mp_crypto_wipe(&c0, sizeof(c0));
		mp_crypto_wipe(&c1, sizeof(c1));
	}
	return(TRUE);
}

#ifdef MP_CRYPTO_SCA

static mp_ret_t _aead_tag_shares(_aead_st *st, uint64_t t0[2], uint64_t t1[2]) {
	t0[0] = 0;
	t0[1] = 0;
	t1[0] = 0;
	t1[1] = 0;
	_aead_refresh(st);
	_aead_xor_key(st, 2, 0);
	_aead_xor_key(st, 3, 1);
	if(_aead_perm(st, MP_CRYPTO_ASCON_AEAD128_PA) != TRUE)
		return(FALSE);
	t0[0] = mp_ct_barrier64(st->s[3][0] ^ st->k0[0]);
	t1[0] = mp_ct_barrier64(st->s[4][0] ^ st->k1[0]);
	mp_crypto_mask_scrub(st->rng);
	t0[1] = mp_ct_barrier64(st->s[3][1] ^ st->k0[1]);
	t1[1] = mp_ct_barrier64(st->s[4][1] ^ st->k1[1]);
	mp_crypto_mask_refresh64(st->rng, t0);
	mp_crypto_mask_refresh64(st->rng, t1);
	return(TRUE);
}

static void _aead_open_tag(mp_crypto_mask_rng_t *rng, uint64_t t0[2], uint64_t t1[2], uint8_t *tag, unsigned int taglen) {
	unsigned int n0 = taglen < 8u ? taglen : 8u;
	unsigned int n1 = taglen > 8u ? taglen - 8u : 0u;
	uint64_t w0 = _aead_reveal_sh(rng, t0, n0);
	uint64_t w1 = _aead_reveal_sh(rng, t1, n1);

	_aead_put(tag, taglen, w0, w1);
	mp_crypto_wipe(&w0, sizeof(w0));
	mp_crypto_wipe(&w1, sizeof(w1));
}

/* 1 when the requested prefix differs. The tag shares stay masked; the bit is the decision. */
static uint32_t _aead_tag_diff(mp_crypto_mask_rng_t *rng, uint64_t t0[2], uint64_t t1[2], const uint8_t *tag, unsigned int taglen) {
	uint32_t acc[2];
	uint32_t part[2];
	unsigned int i;
	unsigned int filled = 0;
	uint32_t bit;

	acc[0] = 0;
	acc[1] = 0;
	part[0] = 0;
	part[1] = 0;
	for(i = 0; i < taglen; i++) {
		const uint64_t *w = i < 8u ? t0 : t1;
		unsigned int boff = i < 8u ? i : i - 8u;
		unsigned int shift = boff << 3;
		uint32_t b0 = (uint32_t)((w[0] >> shift) & 0xffu);
		uint32_t b1;

		mp_crypto_mask_scrub(rng);
		b1 = (uint32_t)((w[1] >> shift) & 0xffu);
		b0 ^= tag[i];
		part[0] = mp_ct_barrier(part[0] ^ (b0 << (filled << 3)));
		mp_crypto_mask_scrub(rng);
		part[1] = mp_ct_barrier(part[1] ^ (b1 << (filled << 3)));
		filled++;
		if(filled == 4u || i + 1u == taglen) {
			mp_crypto_mask_or(rng, acc, acc, part);
			part[0] = 0;
			part[1] = 0;
			filled = 0;
		}
		mp_crypto_wipe(&b0, sizeof(b0));
		mp_crypto_wipe(&b1, sizeof(b1));
	}
	bit = mp_crypto_mask_is_zero(rng, acc) ^ 1u;
	mp_crypto_wipe(acc, sizeof(acc));
	mp_crypto_wipe(part, sizeof(part));
	return(bit);
}

static mp_ret_t _aead_seal_tag(_aead_st *st, uint8_t *tag, unsigned int taglen) {
	uint64_t t0[2];
	uint64_t t1[2];
	mp_ret_t ok = _aead_tag_shares(st, t0, t1);

	if(ok == TRUE)
		_aead_open_tag(st->rng, t0, t1, tag, taglen);
	mp_crypto_wipe(t0, sizeof(t0));
	mp_crypto_wipe(t1, sizeof(t1));
	return(ok);
}

static mp_ret_t _aead_check_tag(_aead_st *st, const uint8_t *tag, unsigned int taglen, uint32_t *diff) {
	uint64_t t0[2];
	uint64_t t1[2];
	mp_ret_t ok = _aead_tag_shares(st, t0, t1);

	if(ok == TRUE)
		*diff = _aead_tag_diff(st->rng, t0, t1, tag, taglen);
	mp_crypto_wipe(t0, sizeof(t0));
	mp_crypto_wipe(t1, sizeof(t1));
	return(ok);
}

#else

static mp_ret_t _aead_tag_words(_aead_st *st, uint64_t *t0, uint64_t *t1) {
	_aead_xor_key(st, 2, 0);
	_aead_xor_key(st, 3, 1);
	if(_aead_perm(st, MP_CRYPTO_ASCON_AEAD128_PA) != TRUE)
		return(FALSE);
	*t0 = mp_ct_barrier64(st->s[3] ^ st->k0);
	*t1 = mp_ct_barrier64(st->s[4] ^ st->k1);
	return(TRUE);
}

static mp_ret_t _aead_seal_tag(_aead_st *st, uint8_t *tag, unsigned int taglen) {
	uint64_t t0 = 0;
	uint64_t t1 = 0;
	unsigned int n0 = taglen < 8u ? taglen : 8u;
	unsigned int n1 = taglen > 8u ? taglen - 8u : 0u;

	if(_aead_tag_words(st, &t0, &t1) != TRUE)
		return(FALSE);
	_aead_put(tag, taglen, t0 & _aead_low(n0), t1 & _aead_low(n1));
	mp_crypto_wipe(&t0, sizeof(t0));
	mp_crypto_wipe(&t1, sizeof(t1));
	return(TRUE);
}

static mp_ret_t _aead_check_tag(_aead_st *st, const uint8_t *tag, unsigned int taglen, uint32_t *diff) {
	uint64_t t0 = 0;
	uint64_t t1 = 0;
	uint8_t full[MP_CRYPTO_ASCON_AEAD128_TAG];

	if(_aead_tag_words(st, &t0, &t1) != TRUE)
		return(FALSE);
	mp_crypto_ascon_le_put(full, 8, t0);
	mp_crypto_ascon_le_put(full + 8, 8, t1);
	*diff = mp_ct_memneq(full, tag, taglen);
	mp_crypto_wipe(full, sizeof(full));
	mp_crypto_wipe(&t0, sizeof(t0));
	mp_crypto_wipe(&t1, sizeof(t1));
	return(TRUE);
}

#endif

static mp_ret_t _aead_pass(void *rng, const uint8_t *key, const uint8_t *nmask, const uint8_t *nonce, const uint8_t *ad, uint64_t adlen, const uint8_t *in, uint8_t *out, uint64_t len, int mode, const uint8_t *tag_in, uint8_t *tag_out, unsigned int taglen, uint32_t *diff, uint64_t *written) {
	_aead_st st;
	mp_ret_t ok = FALSE;

	*written = 0;
	if(diff)
		*diff = 1u;
	mp_crypto_wipe(&st, sizeof(st));
#ifdef MP_CRYPTO_SCA
	st.rng = rng;
#else
	(void)rng;
#endif
	if(_aead_init(&st, key, nmask, nonce) != TRUE)
		goto done;
	if(_aead_ad(&st, ad, adlen) != TRUE)
		goto done;
	if(_aead_crypt(&st, in, out, len, mode, written) != TRUE)
		goto done;
	if(mode == _AEAD_ENC) {
		if(_aead_seal_tag(&st, tag_out, taglen) != TRUE)
			goto done;
	} else if(mode == _AEAD_DEC) {
		if(_aead_check_tag(&st, tag_in, taglen, diff) != TRUE)
			goto done;
	}
	ok = TRUE;
done:
	mp_crypto_wipe(&st, sizeof(st));
	return(ok);
}

static int _aead_span(const void *a, uint64_t an, const void *b, uint64_t bn, int same_ok) {
	uintptr_t aa;
	uintptr_t bb;
	uintptr_t ae;
	uintptr_t be;

	if(!an || !bn || !a || !b)
		return(0);
	if(_aead_big(an) || _aead_big(bn))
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

static int _aead_hits_inputs(const void *out, uint64_t len, const void *key, unsigned int keylen, const void *nmask, unsigned int nmasklen, const void *nonce, unsigned int noncelen, const void *aad, uint64_t aadlen) {
	return(_aead_span(out, len, key, keylen, 0) || _aead_span(out, len, nmask, nmasklen, 0) ||
		_aead_span(out, len, nonce, noncelen, 0) || _aead_span(out, len, aad, aadlen, 0));
}

static int _aead_args(const void *key, unsigned int keylen, const void *nmask, unsigned int nmasklen, const void *nonce, unsigned int noncelen, const void *aad, uint64_t aadlen, const void *in, uint64_t len, void *out, const void *tag, unsigned int taglen) {
	int masked = (nmask != NULL) || (nmasklen != 0u);

	if(!key || keylen != MP_CRYPTO_ASCON_AEAD128_KEY || !nonce || noncelen != MP_CRYPTO_ASCON_AEAD128_NONCE)
		return(0);
	if(!tag || taglen < MP_CRYPTO_ASCON_AEAD128_TAG_MIN || taglen > MP_CRYPTO_ASCON_AEAD128_TAG)
		return(0);
	if(masked && (!nmask || nmasklen != MP_CRYPTO_ASCON_AEAD128_KEY))
		return(0);
	if(aadlen > MP_CRYPTO_ASCON_AEAD128_MAX || len > MP_CRYPTO_ASCON_AEAD128_MAX)
		return(0);
	if(_aead_big(aadlen) || _aead_big(len))
		return(0);
	if(aadlen && !aad)
		return(0);
	if(len && (!in || !out))
		return(0);
	if(_aead_span(in, len, out, len, 1))
		return(0);
	if(_aead_hits_inputs(out, len, key, keylen, nmask, nmasklen, nonce, noncelen, aad, aadlen))
		return(0);
	if(_aead_span(tag, taglen, out, len, 0) || _aead_span(tag, taglen, in, len, 0))
		return(0);
	return(1);
}

static void _aead_drop(void *p, uint64_t n) {
	if(n && p && !_aead_big(n))
		mp_crypto_wipe(p, (size_t)n);
}

static mp_ret_t _aead_encrypt(const void *key, unsigned int keylen, const void *nmask, unsigned int nmasklen, const void *nonce, unsigned int noncelen, const void *aad, uint64_t aadlen, const void *pt, uint64_t ptlen, uint8_t *ct, uint8_t *tag, unsigned int taglen) {
	uint64_t written = 0;
	mp_ret_t ok;
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t rng;
#endif

	if(!_aead_args(key, keylen, nmask, nmasklen, nonce, noncelen, aad, aadlen, pt, ptlen, ct, tag, taglen))
		return(FALSE);
	if(_aead_hits_inputs(tag, taglen, key, keylen, nmask, nmasklen, nonce, noncelen, aad, aadlen))
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	ok = _aead_pass(&rng, key, nmask, nonce, aad, aadlen, pt, ct, ptlen, _AEAD_ENC, NULL, tag, taglen, NULL, &written);
	mp_crypto_mask_stop(&rng);
#else
	ok = _aead_pass(NULL, key, nmask, nonce, aad, aadlen, pt, ct, ptlen, _AEAD_ENC, NULL, tag, taglen, NULL, &written);
#endif
	if(ok == TRUE) {
		if(ptlen)
			mp_ct_public_mem(ct, (size_t)ptlen);
		mp_ct_public_mem(tag, taglen);
	} else
		_aead_drop(ct, written);
	return(ok);
}

static mp_ret_t _aead_decrypt(const void *key, unsigned int keylen, const void *nmask, unsigned int nmasklen, const void *nonce, unsigned int noncelen, const void *aad, uint64_t aadlen, const void *ct, uint64_t ctlen, const void *tag, unsigned int taglen, uint8_t *pt) {
	uint64_t written = 0;
	uint32_t diff = 1u;
	mp_ret_t ok;
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t rng;
#endif

	if(!_aead_args(key, keylen, nmask, nmasklen, nonce, noncelen, aad, aadlen, ct, ctlen, pt, tag, taglen))
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	ok = _aead_pass(&rng, key, nmask, nonce, aad, aadlen, ct, NULL, ctlen, _AEAD_DEC, tag, NULL, taglen, &diff, &written);
	mp_crypto_mask_stop(&rng);
#else
	ok = _aead_pass(NULL, key, nmask, nonce, aad, aadlen, ct, NULL, ctlen, _AEAD_DEC, tag, NULL, taglen, &diff, &written);
#endif
	if(ok != TRUE)
		return(FALSE);
	if(mp_ct_public(diff))
		return(FALSE);
	if(!ctlen)
		return(TRUE);
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	ok = _aead_pass(&rng, key, nmask, nonce, aad, aadlen, ct, pt, ctlen, _AEAD_OPEN, NULL, NULL, taglen, NULL, &written);
	mp_crypto_mask_stop(&rng);
#else
	ok = _aead_pass(NULL, key, nmask, nonce, aad, aadlen, ct, pt, ctlen, _AEAD_OPEN, NULL, NULL, taglen, NULL, &written);
#endif
	if(ok != TRUE) {
		_aead_drop(pt, written);
		return(FALSE);
	}
	return(TRUE);
}

mp_ret_t mp_crypto_ascon_aead128_encrypt(const void *key, unsigned int keylen, const void *nonce, unsigned int noncelen, const void *aad, uint64_t aadlen, const void *pt, uint64_t ptlen, uint8_t *ct, uint8_t *tag, unsigned int taglen) {
	return(_aead_encrypt(key, keylen, NULL, 0, nonce, noncelen, aad, aadlen, pt, ptlen, ct, tag, taglen));
}

mp_ret_t mp_crypto_ascon_aead128_decrypt(const void *key, unsigned int keylen, const void *nonce, unsigned int noncelen, const void *aad, uint64_t aadlen, const void *ct, uint64_t ctlen, const void *tag, unsigned int taglen, uint8_t *pt) {
	return(_aead_decrypt(key, keylen, NULL, 0, nonce, noncelen, aad, aadlen, ct, ctlen, tag, taglen, pt));
}

mp_ret_t mp_crypto_ascon_aead128_nmask_encrypt(const void *key, unsigned int keylen, const void *nmask, unsigned int nmasklen, const void *nonce, unsigned int noncelen, const void *aad, uint64_t aadlen, const void *pt, uint64_t ptlen, uint8_t *ct, uint8_t *tag, unsigned int taglen) {
	return(_aead_encrypt(key, keylen, nmask, nmasklen, nonce, noncelen, aad, aadlen, pt, ptlen, ct, tag, taglen));
}

mp_ret_t mp_crypto_ascon_aead128_nmask_decrypt(const void *key, unsigned int keylen, const void *nmask, unsigned int nmasklen, const void *nonce, unsigned int noncelen, const void *aad, uint64_t aadlen, const void *ct, uint64_t ctlen, const void *tag, unsigned int taglen, uint8_t *pt) {
	return(_aead_decrypt(key, keylen, nmask, nmasklen, nonce, noncelen, aad, aadlen, ct, ctlen, tag, taglen, pt));
}

/** @} */

#endif
