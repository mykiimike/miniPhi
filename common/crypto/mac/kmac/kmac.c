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

#ifdef SUPPORT_COMMON_CRYPTO_MAC_KMAC

#include "kmac.h"
#include <crypto/ct.h>
#ifdef MP_CRYPTO_SCA
	#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonKmac KMAC

@ingroup mpCommon

@brief NIST SP 800-185 KMAC128, KMAC256, KMACXOF128 and KMACXOF256

KMAC is cSHAKE with N = "KMAC". The key is encoded and byte-padded to
the sponge rate, then the message, then right_encode of the output
length in bits. The XOF variants encode length 0 so a later squeeze
can take any length. An empty key is refused: KMAC is a keyed MAC.
The customization string S may be empty.

The key is secret. The message and S are public. The tag is public.
The sponge is the existing Keccak of CRYPTO_HASH_SHAKE, or the masked
Keccak of MASK under MP_CRYPTO_SCA. Missing mask entropy fails closed
and writes no tag.

@{
*/

#define _KMAC_CSHAKE_PAD 0x04u

static const uint8_t _kmac_n[4] = { 0x4b, 0x4d, 0x41, 0x43 };

static int _kmac_overlap(const void *a, unsigned int an, const void *b, unsigned int bn) {
	uintptr_t x = (uintptr_t)a;
	uintptr_t y = (uintptr_t)b;

	if(!an || !bn)
		return(0);
	if(x < y)
		return(an > (unsigned int)(y - x));
	if(y < x)
		return(bn > (unsigned int)(x - y));
	return(1);
}

static void _kmac_kill(mp_crypto_kmac_t *ctx) {
	if(!ctx)
		return;
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_keccak_wipe(&ctx->mk);
#endif
	mp_crypto_wipe(ctx, sizeof(*ctx));
}

static unsigned int _kmac_left_encode(uint8_t *out, uint64_t x) {
	uint8_t tmp[8];
	unsigned int n = 0;
	unsigned int i;
	uint64_t t = x;

	do {
		tmp[n] = (uint8_t)t;
		n++;
		t >>= 8;
	} while(t);
	out[0] = (uint8_t)n;
	for(i = 0; i < n; i++)
		out[1u + i] = tmp[n - 1u - i];
	return(n + 1u);
}

static unsigned int _kmac_right_encode(uint8_t *out, uint64_t x) {
	uint8_t tmp[8];
	unsigned int n = 0;
	unsigned int i;
	uint64_t t = x;

	do {
		tmp[n] = (uint8_t)t;
		n++;
		t >>= 8;
	} while(t);
	for(i = 0; i < n; i++)
		out[i] = tmp[n - 1u - i];
	out[n] = (uint8_t)n;
	return(n + 1u);
}

static unsigned int _kmac_pad_zeros(unsigned int filled, unsigned int rate) {
	unsigned int rem = filled;

	while(rem >= rate)
		rem -= rate;
	if(!rem)
		return(0);
	return(rate - rem);
}

#ifndef MP_CRYPTO_SCA

static void _kmac_absorb_zeros_plain(mp_crypto_keccak_t *k, unsigned int n) {
	uint8_t z[16];
	unsigned int i;

	for(i = 0; i < 16u; i++)
		z[i] = 0;
	while(n) {
		unsigned int take = n < 16u ? n : 16u;

		mp_crypto_keccak_absorb(k, z, take);
		n -= take;
	}
}

static mp_ret_t _kmac_init_plain(mp_crypto_kmac_t *ctx, unsigned int rate, unsigned int xof, const void *key, unsigned int keylen, const void *S, unsigned int slen) {
	uint8_t enc[10];
	unsigned int n;
	unsigned int filled;
	const uint8_t *kb = key;

	mp_crypto_keccak_init(&ctx->k, rate, _KMAC_CSHAKE_PAD);

	n = _kmac_left_encode(enc, rate);
	mp_crypto_keccak_absorb(&ctx->k, enc, n);
	filled = n;
	n = _kmac_left_encode(enc, 32);
	mp_crypto_keccak_absorb(&ctx->k, enc, n);
	filled += n;
	mp_crypto_keccak_absorb(&ctx->k, _kmac_n, 4);
	filled += 4u;
	n = _kmac_left_encode(enc, (uint64_t)slen * 8u);
	mp_crypto_keccak_absorb(&ctx->k, enc, n);
	filled += n;
	if(slen)
		mp_crypto_keccak_absorb(&ctx->k, S, slen);
	filled += slen;
	n = _kmac_pad_zeros(filled, rate);
	_kmac_absorb_zeros_plain(&ctx->k, n);

	n = _kmac_left_encode(enc, rate);
	mp_crypto_keccak_absorb(&ctx->k, enc, n);
	filled = n;
	n = _kmac_left_encode(enc, (uint64_t)keylen * 8u);
	mp_crypto_keccak_absorb(&ctx->k, enc, n);
	filled += n;
	mp_crypto_keccak_absorb(&ctx->k, kb, keylen);
	filled += keylen;
	n = _kmac_pad_zeros(filled, rate);
	_kmac_absorb_zeros_plain(&ctx->k, n);

	mp_crypto_wipe(enc, sizeof(enc));
	ctx->live = 1;
	ctx->xof = (uint8_t)xof;
	ctx->rate = (uint8_t)rate;
	return(TRUE);
}

static mp_ret_t _kmac_finish_plain(mp_crypto_kmac_t *ctx, uint8_t *tag, unsigned int taglen) {
	uint8_t enc[10];
	unsigned int n;
	uint64_t L = ctx->xof ? 0 : ((uint64_t)taglen * 8u);

	n = _kmac_right_encode(enc, L);
	mp_crypto_keccak_absorb(&ctx->k, enc, n);
	mp_crypto_keccak_pad(&ctx->k);
	mp_crypto_keccak_squeeze(&ctx->k, tag, taglen);
	mp_crypto_wipe(enc, sizeof(enc));
	return(TRUE);
}

#else /* MP_CRYPTO_SCA */

static void _kmac_absorb_zeros_masked(mp_crypto_mask_keccak_t *mk, mp_crypto_mask_rng_t *rng, unsigned int n) {
	uint8_t z[16];
	unsigned int i;

	for(i = 0; i < 16u; i++)
		z[i] = 0;
	while(n) {
		unsigned int take = n < 16u ? n : 16u;

		mp_crypto_mask_keccak_absorb(mk, rng, z, NULL, take);
		n -= take;
	}
}

static void _kmac_absorb_key_masked(mp_crypto_mask_keccak_t *mk, mp_crypto_mask_rng_t *rng, const uint8_t *key, unsigned int keylen) {
	uint8_t k0[16];
	uint8_t k1[16];
	unsigned int i;

	while(keylen) {
		unsigned int take = keylen < 16u ? keylen : 16u;

		mp_crypto_mask_fill(rng, k1, take);
		for(i = 0; i < take; i++)
			k0[i] = (uint8_t)(key[i] ^ k1[i]);
		mp_crypto_mask_keccak_absorb(mk, rng, k0, k1, take);
		MP_CRYPTO_MASK_PROBE(k0[0]);
		mp_crypto_wipe(k0, sizeof(k0));
		mp_crypto_wipe(k1, sizeof(k1));
		key += take;
		keylen -= take;
	}
}

static mp_ret_t _kmac_init_masked(mp_crypto_kmac_t *ctx, unsigned int rate, unsigned int xof, const void *key, unsigned int keylen, const void *S, unsigned int slen) {
	mp_crypto_mask_rng_t rng;
	uint8_t enc[10];
	unsigned int n;
	unsigned int filled;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	mp_crypto_mask_keccak_init(&ctx->mk, rate, _KMAC_CSHAKE_PAD);

	n = _kmac_left_encode(enc, rate);
	mp_crypto_mask_keccak_absorb(&ctx->mk, &rng, enc, NULL, n);
	filled = n;
	n = _kmac_left_encode(enc, 32);
	mp_crypto_mask_keccak_absorb(&ctx->mk, &rng, enc, NULL, n);
	filled += n;
	mp_crypto_mask_keccak_absorb(&ctx->mk, &rng, _kmac_n, NULL, 4);
	filled += 4u;
	n = _kmac_left_encode(enc, (uint64_t)slen * 8u);
	mp_crypto_mask_keccak_absorb(&ctx->mk, &rng, enc, NULL, n);
	filled += n;
	if(slen)
		mp_crypto_mask_keccak_absorb(&ctx->mk, &rng, S, NULL, slen);
	filled += slen;
	n = _kmac_pad_zeros(filled, rate);
	_kmac_absorb_zeros_masked(&ctx->mk, &rng, n);

	n = _kmac_left_encode(enc, rate);
	mp_crypto_mask_keccak_absorb(&ctx->mk, &rng, enc, NULL, n);
	filled = n;
	n = _kmac_left_encode(enc, (uint64_t)keylen * 8u);
	mp_crypto_mask_keccak_absorb(&ctx->mk, &rng, enc, NULL, n);
	filled += n;
	_kmac_absorb_key_masked(&ctx->mk, &rng, key, keylen);
	filled += keylen;
	n = _kmac_pad_zeros(filled, rate);
	_kmac_absorb_zeros_masked(&ctx->mk, &rng, n);

	mp_crypto_wipe(enc, sizeof(enc));
	mp_crypto_mask_stop(&rng);
	ctx->live = 1;
	ctx->xof = (uint8_t)xof;
	ctx->rate = (uint8_t)rate;
	ctx->masked = 1;
	return(TRUE);
}

static mp_ret_t _kmac_absorb_masked(mp_crypto_kmac_t *ctx, const uint8_t *data, unsigned int size) {
	mp_crypto_mask_rng_t rng;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	mp_crypto_mask_keccak_absorb(&ctx->mk, &rng, data, NULL, size);
	mp_crypto_mask_stop(&rng);
	return(TRUE);
}

static mp_ret_t _kmac_squeeze_masked(mp_crypto_kmac_t *ctx, uint8_t *out0, uint8_t *out1, unsigned int taglen, unsigned int open) {
	mp_crypto_mask_rng_t rng;
	uint8_t enc[10];
	uint8_t s0[32];
	uint8_t s1[32];
	unsigned int n;
	unsigned int i;
	uint64_t L = ctx->xof ? 0 : ((uint64_t)taglen * 8u);

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	n = _kmac_right_encode(enc, L);
	mp_crypto_mask_keccak_absorb(&ctx->mk, &rng, enc, NULL, n);
	while(taglen) {
		unsigned int take = taglen < 32u ? taglen : 32u;

		mp_crypto_mask_keccak_squeeze(&ctx->mk, &rng, s0, s1, take);
		if(open) {
			/* the tag is the MAC handed back to the caller */
			for(i = 0; i < take; i++)
				out0[i] = (uint8_t)(mp_ct_barrier(s0[i]) ^ mp_ct_barrier(s1[i]));
			out0 += take;
		}
		else {
			for(i = 0; i < take; i++) {
				out0[i] = s0[i];
				out1[i] = s1[i];
			}
			out0 += take;
			out1 += take;
		}
		taglen -= take;
	}
	mp_crypto_wipe(enc, sizeof(enc));
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_mask_stop(&rng);
	return(TRUE);
}

#endif /* MP_CRYPTO_SCA */

static mp_ret_t _kmac_init(mp_crypto_kmac_t *ctx, unsigned int rate, unsigned int xof, const void *key, unsigned int keylen, const void *S, unsigned int slen) {
	if(!ctx)
		return(FALSE);
	_kmac_kill(ctx);
	if(!key || !keylen)
		return(FALSE);
	if(slen && !S)
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	if(_kmac_init_masked(ctx, rate, xof, key, keylen, S, slen) != TRUE) {
		_kmac_kill(ctx);
		return(FALSE);
	}
	return(TRUE);
#else
	if(_kmac_init_plain(ctx, rate, xof, key, keylen, S, slen) != TRUE) {
		_kmac_kill(ctx);
		return(FALSE);
	}
	return(TRUE);
#endif
}

mp_ret_t mp_crypto_kmac128_init(mp_crypto_kmac_t *ctx, const void *key, unsigned int keylen, const void *S, unsigned int slen) {
	return(_kmac_init(ctx, MP_CRYPTO_KMAC128_RATE, 0, key, keylen, S, slen));
}

mp_ret_t mp_crypto_kmac256_init(mp_crypto_kmac_t *ctx, const void *key, unsigned int keylen, const void *S, unsigned int slen) {
	return(_kmac_init(ctx, MP_CRYPTO_KMAC256_RATE, 0, key, keylen, S, slen));
}

mp_ret_t mp_crypto_kmacxof128_init(mp_crypto_kmac_t *ctx, const void *key, unsigned int keylen, const void *S, unsigned int slen) {
	return(_kmac_init(ctx, MP_CRYPTO_KMAC128_RATE, 1, key, keylen, S, slen));
}

mp_ret_t mp_crypto_kmacxof256_init(mp_crypto_kmac_t *ctx, const void *key, unsigned int keylen, const void *S, unsigned int slen) {
	return(_kmac_init(ctx, MP_CRYPTO_KMAC256_RATE, 1, key, keylen, S, slen));
}

void mp_crypto_kmac_update(mp_crypto_kmac_t *ctx, const void *data, unsigned int size) {
	if(!ctx || !ctx->live)
		return;
	if(size && !data) {
		_kmac_kill(ctx);
		return;
	}
	if(!size)
		return;
#ifdef MP_CRYPTO_SCA
	if(!ctx->masked || _kmac_absorb_masked(ctx, (const uint8_t *)data, size) != TRUE)
		_kmac_kill(ctx);
#else
	mp_crypto_keccak_absorb(&ctx->k, data, size);
#endif
}

unsigned int mp_crypto_kmac_final(mp_crypto_kmac_t *ctx, uint8_t *tag, unsigned int taglen) {
	if(!ctx || !ctx->live)
		return(0);
	if(!tag || !taglen || _kmac_overlap(tag, taglen, ctx, sizeof(*ctx)))
		return(0);
#ifdef MP_CRYPTO_SCA
	if(!ctx->masked || _kmac_squeeze_masked(ctx, tag, NULL, taglen, 1) != TRUE) {
		_kmac_kill(ctx);
		return(0);
	}
#else
	if(_kmac_finish_plain(ctx, tag, taglen) != TRUE) {
		_kmac_kill(ctx);
		return(0);
	}
#endif
	_kmac_kill(ctx);
	return(taglen);
}

#ifdef MP_CRYPTO_SCA
unsigned int mp_crypto_kmac_final_shares(mp_crypto_kmac_t *ctx, uint8_t *out0, uint8_t *out1, unsigned int taglen) {
	if(!ctx || !ctx->live)
		return(0);
	if(!out0 || !out1 || !taglen)
		return(0);
	if(_kmac_overlap(out0, taglen, out1, taglen) || _kmac_overlap(out0, taglen, ctx, sizeof(*ctx)) || _kmac_overlap(out1, taglen, ctx, sizeof(*ctx)))
		return(0);
	if(!ctx->masked || _kmac_squeeze_masked(ctx, out0, out1, taglen, 0) != TRUE) {
		_kmac_kill(ctx);
		return(0);
	}
	_kmac_kill(ctx);
	return(taglen);
}
#endif

void mp_crypto_kmac_free(mp_crypto_kmac_t *ctx) {
	_kmac_kill(ctx);
}

static unsigned int _kmac_shot(mp_ret_t (*init)(mp_crypto_kmac_t *, const void *, unsigned int, const void *, unsigned int), const void *key, unsigned int keylen, const void *data, unsigned int size, const void *S, unsigned int slen, uint8_t *tag, unsigned int taglen) {
	mp_crypto_kmac_t ctx;
	unsigned int n;

	if(!tag || !taglen)
		return(0);
	if(size && !data)
		return(0);
	if(init(&ctx, key, keylen, S, slen) != TRUE)
		return(0);
	mp_crypto_kmac_update(&ctx, data, size);
	n = mp_crypto_kmac_final(&ctx, tag, taglen);
	if(n != taglen)
		mp_crypto_wipe(tag, taglen);
	return(n);
}

unsigned int mp_crypto_kmac128(const void *key, unsigned int keylen, const void *data, unsigned int size, const void *S, unsigned int slen, uint8_t *tag, unsigned int taglen) {
	return(_kmac_shot(mp_crypto_kmac128_init, key, keylen, data, size, S, slen, tag, taglen));
}

unsigned int mp_crypto_kmac256(const void *key, unsigned int keylen, const void *data, unsigned int size, const void *S, unsigned int slen, uint8_t *tag, unsigned int taglen) {
	return(_kmac_shot(mp_crypto_kmac256_init, key, keylen, data, size, S, slen, tag, taglen));
}

unsigned int mp_crypto_kmacxof128(const void *key, unsigned int keylen, const void *data, unsigned int size, const void *S, unsigned int slen, uint8_t *tag, unsigned int taglen) {
	return(_kmac_shot(mp_crypto_kmacxof128_init, key, keylen, data, size, S, slen, tag, taglen));
}

unsigned int mp_crypto_kmacxof256(const void *key, unsigned int keylen, const void *data, unsigned int size, const void *S, unsigned int slen, uint8_t *tag, unsigned int taglen) {
	return(_kmac_shot(mp_crypto_kmacxof256_init, key, keylen, data, size, S, slen, tag, taglen));
}

/**@}*/

#endif
