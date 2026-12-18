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

#ifdef SUPPORT_COMMON_CRYPTO_MAC_CMAC

#include "cmac.h"
#include <crypto/ct.h>
#ifdef MP_CRYPTO_SCA
	#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonCmac AES-CMAC

@ingroup mpCommon

@brief AES-CMAC (NIST SP 800-38B, RFC 4493)

CMAC over AES. The key is 16, 24 or 32 bytes, the lengths
mp_crypto_aes_init() accepts. The tag is 16 bytes. An empty message is
valid. Subkeys K1 and K2 come from L = AES_K(0) by doubling in
GF(2^128). The last block is xor-ed with K1 when it is complete and
with K2 when it is padded with 10*. Completeness depends on the
message length, which is public; the select still uses mp_ct_cmov
or mp_crypto_mask_select.

The key is secret. The message is public. The tag is public.
With MP_CRYPTO_SCA the AES schedule, L, K1, K2 and the CBC state stay
Boolean shares. L is AES_K(0) through mp_crypto_aes_block_shares() and
is not opened. Hardware AES follows the AES module: without SCA the
existing mp_crypto_aes_update_block() path, with SCA masked software
unless the AES module already runs hardware with MP_ARCH_AES_SCA.
This file does not add an accelerator path. Missing mask entropy
fails closed and writes no tag.

@{
*/

static int _cmac_overlap(const void *a, unsigned int an, const void *b, unsigned int bn) {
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

static void _cmac_kill(mp_crypto_cmac_t *ctx) {
	if(!ctx)
		return;
	mp_crypto_aes_free(&ctx->aes);
	mp_crypto_wipe(ctx, sizeof(*ctx));
}

static int _cmac_keylen(unsigned int keylen) {
	return(keylen == 16u || keylen == 24u || keylen == 32u);
}

#ifndef MP_CRYPTO_SCA

/* Left shift of a 128-bit big-endian block, then xor 0x87 when the
 * incoming high bit is set. The high bit of L is secret. */
static void _cmac_dbl(uint8_t out[16], const uint8_t in[16]) {
	unsigned int i;
	uint8_t carry = 0;
	uint8_t msb = (uint8_t)(in[0] >> 7);
	uint8_t mask;

	i = 16;
	while(i--) {
		uint8_t next = (uint8_t)(in[i] >> 7);

		out[i] = (uint8_t)((uint8_t)(in[i] << 1) | carry);
		carry = next;
	}
	mask = (uint8_t)mp_ct_mask(msb);
	out[15] = (uint8_t)(out[15] ^ (mask & 0x87u));
	mp_crypto_wipe(&carry, sizeof(carry));
	mp_crypto_wipe(&msb, sizeof(msb));
	mp_crypto_wipe(&mask, sizeof(mask));
}

static mp_ret_t _cmac_block(mp_crypto_cmac_t *ctx, const uint8_t *block) {
	unsigned int i;
	uint8_t in[16];

	for(i = 0; i < 16u; i++)
		in[i] = (uint8_t)(ctx->x[i] ^ block[i]);
	if(mp_crypto_aes_update_block(&ctx->aes, in, 16, ctx->x) != 16u) {
		mp_crypto_wipe(in, sizeof(in));
		return(FALSE);
	}
	mp_crypto_wipe(in, sizeof(in));
	return(TRUE);
}

static mp_ret_t _cmac_init_plain(mp_crypto_cmac_t *ctx, const void *key, unsigned int keylen) {
	uint8_t zero[16];
	uint8_t L[16];
	unsigned int i;

	if(mp_crypto_aes_init(&ctx->aes, key, keylen) != TRUE)
		return(FALSE);
	for(i = 0; i < 16u; i++)
		zero[i] = 0;
	if(mp_crypto_aes_update_block(&ctx->aes, zero, 16, L) != 16u) {
		mp_crypto_wipe(L, sizeof(L));
		return(FALSE);
	}
	_cmac_dbl(ctx->k1, L);
	_cmac_dbl(ctx->k2, ctx->k1);
	mp_crypto_wipe(L, sizeof(L));
	mp_crypto_wipe(zero, sizeof(zero));
	for(i = 0; i < 16u; i++)
		ctx->x[i] = 0;
	ctx->used = 0;
	ctx->live = 1;
	return(TRUE);
}

static mp_ret_t _cmac_absorb_plain(mp_crypto_cmac_t *ctx, const uint8_t *data, unsigned int size) {
	while(size) {
		unsigned int room;
		unsigned int take;
		unsigned int i;

		if(ctx->used == 16u) {
			if(_cmac_block(ctx, ctx->buf) != TRUE)
				return(FALSE);
			mp_crypto_wipe(ctx->buf, sizeof(ctx->buf));
			ctx->used = 0;
		}
		room = 16u - ctx->used;
		take = size < room ? size : room;
		for(i = 0; i < take; i++)
			ctx->buf[ctx->used + i] = data[i];
		ctx->used = (uint8_t)(ctx->used + take);
		data += take;
		size -= take;
	}
	return(TRUE);
}

static mp_ret_t _cmac_finish_plain(mp_crypto_cmac_t *ctx, uint8_t *tag) {
	uint8_t last[16];
	uint8_t sub[16];
	unsigned int i;
	uint32_t complete = (ctx->used == 16u);

	for(i = 0; i < 16u; i++) {
		uint8_t b = 0;

		if(i < ctx->used)
			b = ctx->buf[i];
		else if(i == ctx->used)
			b = 0x80;
		last[i] = b;
	}
	for(i = 0; i < 16u; i++)
		sub[i] = ctx->k2[i];
	mp_ct_cmov(sub, ctx->k1, 16, complete);
	for(i = 0; i < 16u; i++)
		last[i] = (uint8_t)(last[i] ^ sub[i]);
	if(_cmac_block(ctx, last) != TRUE) {
		mp_crypto_wipe(last, sizeof(last));
		mp_crypto_wipe(sub, sizeof(sub));
		return(FALSE);
	}
	for(i = 0; i < 16u; i++)
		tag[i] = ctx->x[i];
	mp_crypto_wipe(last, sizeof(last));
	mp_crypto_wipe(sub, sizeof(sub));
	return(TRUE);
}

#else /* MP_CRYPTO_SCA */

static void _cmac_refresh16(mp_crypto_mask_rng_t *rng, uint8_t *a, uint8_t *b) {
	mp_crypto_mask_refresh_bytes(rng, a, b, 16);
	MP_CRYPTO_MASK_PROBE((uint32_t)a[0] | ((uint32_t)a[1] << 8) | ((uint32_t)a[2] << 16) | ((uint32_t)a[3] << 24));
}

static uint32_t _cmac_load_be(const uint8_t *p) {
	return(((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3]);
}

static void _cmac_store_be(uint8_t *p, uint32_t w) {
	p[0] = (uint8_t)(w >> 24);
	p[1] = (uint8_t)(w >> 16);
	p[2] = (uint8_t)(w >> 8);
	p[3] = (uint8_t)w;
}

/* Same doubling as the plain path, share by share. The high bit of L
 * stays shared: mp_crypto_mask_select picks the xor with 0x87. */
static void _cmac_dbl_shares(mp_crypto_mask_rng_t *rng, uint8_t out0[16], uint8_t out1[16], const uint8_t in0[16], const uint8_t in1[16]) {
	unsigned int i;
	uint8_t c0 = 0;
	uint8_t c1 = 0;
	uint32_t bit[2];
	uint32_t mask[2];
	uint32_t plain[2];
	uint32_t mixed[2];
	uint32_t sel[2];

	i = 16;
	while(i--) {
		uint8_t n0 = (uint8_t)(in0[i] >> 7);
		uint8_t n1 = (uint8_t)(in1[i] >> 7);

		out0[i] = (uint8_t)((uint8_t)(in0[i] << 1) | c0);
		out1[i] = (uint8_t)((uint8_t)(in1[i] << 1) | c1);
		c0 = n0;
		c1 = n1;
	}
	bit[0] = c0;
	bit[1] = c1;
	mp_crypto_mask_bit_mask(rng, mask, bit);
	plain[0] = _cmac_load_be(out0 + 12);
	plain[1] = _cmac_load_be(out1 + 12);
	mixed[0] = plain[0] ^ 0x87u;
	mixed[1] = plain[1];
	mp_crypto_mask_select(rng, sel, mask, mixed, plain);
	_cmac_store_be(out0 + 12, sel[0]);
	_cmac_store_be(out1 + 12, sel[1]);
	MP_CRYPTO_MASK_PROBE(out0[0]);
	mp_crypto_wipe(&c0, sizeof(c0));
	mp_crypto_wipe(&c1, sizeof(c1));
	mp_crypto_wipe(bit, sizeof(bit));
	mp_crypto_wipe(mask, sizeof(mask));
	mp_crypto_wipe(plain, sizeof(plain));
	mp_crypto_wipe(mixed, sizeof(mixed));
	mp_crypto_wipe(sel, sizeof(sel));
}

static mp_ret_t _cmac_block_shares(mp_crypto_cmac_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *block) {
	unsigned int i;
	uint8_t in0[16];
	uint8_t in1[16];
	uint8_t out0[16];
	uint8_t out1[16];

	_cmac_refresh16(rng, ctx->x, ctx->x1);
	for(i = 0; i < 16u; i++) {
		in0[i] = (uint8_t)(ctx->x[i] ^ block[i]);
		in1[i] = ctx->x1[i];
	}
	if(mp_crypto_aes_block_shares(&ctx->aes, rng, in0, in1, out0, out1) != 16u) {
		mp_crypto_wipe(in0, sizeof(in0));
		mp_crypto_wipe(in1, sizeof(in1));
		mp_crypto_wipe(out0, sizeof(out0));
		mp_crypto_wipe(out1, sizeof(out1));
		return(FALSE);
	}
	for(i = 0; i < 16u; i++) {
		ctx->x[i] = out0[i];
		ctx->x1[i] = out1[i];
	}
	MP_CRYPTO_MASK_PROBE((uint32_t)ctx->x[0] | ((uint32_t)ctx->x[1] << 8) | ((uint32_t)ctx->x[2] << 16) | ((uint32_t)ctx->x[3] << 24));
	mp_crypto_wipe(in0, sizeof(in0));
	mp_crypto_wipe(in1, sizeof(in1));
	mp_crypto_wipe(out0, sizeof(out0));
	mp_crypto_wipe(out1, sizeof(out1));
	return(TRUE);
}

static mp_ret_t _cmac_init_masked(mp_crypto_cmac_t *ctx, const void *key, unsigned int keylen) {
	mp_crypto_mask_rng_t rng;
	uint8_t zero[16];
	uint8_t L0[16];
	uint8_t L1[16];
	unsigned int i;

	if(mp_crypto_aes_init(&ctx->aes, key, keylen) != TRUE)
		return(FALSE);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	for(i = 0; i < 16u; i++)
		zero[i] = 0;
	/* L = AES_K(0) stays in shares. The zero block is public. */
	if(mp_crypto_aes_block_shares(&ctx->aes, &rng, zero, NULL, L0, L1) != 16u) {
		mp_crypto_mask_stop(&rng);
		mp_crypto_wipe(L0, sizeof(L0));
		mp_crypto_wipe(L1, sizeof(L1));
		return(FALSE);
	}
	_cmac_dbl_shares(&rng, ctx->k1, ctx->k11, L0, L1);
	_cmac_dbl_shares(&rng, ctx->k2, ctx->k21, ctx->k1, ctx->k11);
	_cmac_refresh16(&rng, ctx->k1, ctx->k11);
	_cmac_refresh16(&rng, ctx->k2, ctx->k21);
	for(i = 0; i < 16u; i++) {
		ctx->x[i] = 0;
		ctx->x1[i] = 0;
	}
	_cmac_refresh16(&rng, ctx->x, ctx->x1);
	mp_crypto_wipe(L0, sizeof(L0));
	mp_crypto_wipe(L1, sizeof(L1));
	mp_crypto_wipe(zero, sizeof(zero));
	mp_crypto_mask_stop(&rng);
	ctx->used = 0;
	ctx->live = 1;
	ctx->masked = 1;
	return(TRUE);
}

static mp_ret_t _cmac_absorb_masked(mp_crypto_cmac_t *ctx, const uint8_t *data, unsigned int size) {
	mp_crypto_mask_rng_t rng;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	while(size) {
		unsigned int room;
		unsigned int take;
		unsigned int i;

		if(ctx->used == 16u) {
			if(_cmac_block_shares(ctx, &rng, ctx->buf) != TRUE) {
				mp_crypto_mask_stop(&rng);
				return(FALSE);
			}
			mp_crypto_wipe(ctx->buf, sizeof(ctx->buf));
			ctx->used = 0;
		}
		room = 16u - ctx->used;
		take = size < room ? size : room;
		for(i = 0; i < take; i++)
			ctx->buf[ctx->used + i] = data[i];
		ctx->used = (uint8_t)(ctx->used + take);
		data += take;
		size -= take;
	}
	mp_crypto_mask_stop(&rng);
	return(TRUE);
}

static mp_ret_t _cmac_finish_masked(mp_crypto_cmac_t *ctx, uint8_t *tag) {
	mp_crypto_mask_rng_t rng;
	uint8_t last[16];
	uint8_t sub0[16];
	uint8_t sub1[16];
	unsigned int i;
	uint32_t complete = (ctx->used == 16u);
	uint32_t selmask[2];

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	for(i = 0; i < 16u; i++) {
		uint8_t b = 0;

		if(i < ctx->used)
			b = ctx->buf[i];
		else if(i == ctx->used)
			b = 0x80;
		last[i] = b;
	}
	_cmac_refresh16(&rng, ctx->k1, ctx->k11);
	_cmac_refresh16(&rng, ctx->k2, ctx->k21);
	/* completeness is public: it depends only on the message length */
	selmask[0] = mp_ct_mask(complete);
	selmask[1] = 0;
	for(i = 0; i < 16u; i += 4) {
		uint32_t a[2];
		uint32_t b[2];
		uint32_t d[2];

		a[0] = _cmac_load_be(ctx->k1 + i);
		a[1] = _cmac_load_be(ctx->k11 + i);
		b[0] = _cmac_load_be(ctx->k2 + i);
		b[1] = _cmac_load_be(ctx->k21 + i);
		mp_crypto_mask_select(&rng, d, selmask, a, b);
		_cmac_store_be(sub0 + i, d[0]);
		_cmac_store_be(sub1 + i, d[1]);
		mp_crypto_wipe(a, sizeof(a));
		mp_crypto_wipe(b, sizeof(b));
		mp_crypto_wipe(d, sizeof(d));
	}
	for(i = 0; i < 16u; i++)
		last[i] = (uint8_t)(last[i] ^ sub0[i]);
	/* last already holds the public padded block xor share 0 of the subkey;
	 * xor share 1 into the chaining share 1 by folding it into last as a
	 * public xor of share 0 after moving share 1 of the subkey into x1.
	 * The CBC xor is X xor last_block. last_block = padded xor Ks.
	 * X0 xor (pad xor Ks0) and X1 xor Ks1. */
	for(i = 0; i < 16u; i++)
		ctx->x1[i] = (uint8_t)(ctx->x1[i] ^ sub1[i]);
	if(_cmac_block_shares(ctx, &rng, last) != TRUE) {
		mp_crypto_wipe(last, sizeof(last));
		mp_crypto_wipe(sub0, sizeof(sub0));
		mp_crypto_wipe(sub1, sizeof(sub1));
		mp_crypto_wipe(selmask, sizeof(selmask));
		mp_crypto_mask_stop(&rng);
		return(FALSE);
	}
	_cmac_refresh16(&rng, ctx->x, ctx->x1);
	/* the tag is the MAC handed back to the caller */
	for(i = 0; i < 16u; i++)
		tag[i] = (uint8_t)(mp_ct_barrier(ctx->x[i]) ^ mp_ct_barrier(ctx->x1[i]));
	mp_crypto_wipe(last, sizeof(last));
	mp_crypto_wipe(sub0, sizeof(sub0));
	mp_crypto_wipe(sub1, sizeof(sub1));
	mp_crypto_wipe(selmask, sizeof(selmask));
	mp_crypto_mask_stop(&rng);
	return(TRUE);
}

#endif /* MP_CRYPTO_SCA */

mp_ret_t mp_crypto_cmac_init(mp_crypto_cmac_t *ctx, const void *key, unsigned int keylen) {
	if(!ctx)
		return(FALSE);
	_cmac_kill(ctx);
	if(!key || !_cmac_keylen(keylen))
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	if(_cmac_init_masked(ctx, key, keylen) != TRUE) {
		_cmac_kill(ctx);
		return(FALSE);
	}
	return(TRUE);
#else
	if(_cmac_init_plain(ctx, key, keylen) != TRUE) {
		_cmac_kill(ctx);
		return(FALSE);
	}
	return(TRUE);
#endif
}

void mp_crypto_cmac_update(mp_crypto_cmac_t *ctx, const void *data, unsigned int size) {
	if(!ctx || !ctx->live)
		return;
	if(size && !data) {
		_cmac_kill(ctx);
		return;
	}
	if(!size)
		return;
#ifdef MP_CRYPTO_SCA
	if(!ctx->masked || _cmac_absorb_masked(ctx, (const uint8_t *)data, size) != TRUE)
		_cmac_kill(ctx);
#else
	if(_cmac_absorb_plain(ctx, (const uint8_t *)data, size) != TRUE)
		_cmac_kill(ctx);
#endif
}

unsigned int mp_crypto_cmac_final(mp_crypto_cmac_t *ctx, uint8_t *tag) {
	if(!ctx || !ctx->live)
		return(0);
	if(!tag || _cmac_overlap(tag, MP_CRYPTO_CMAC_SIZE, ctx, sizeof(*ctx)))
		return(0);
#ifdef MP_CRYPTO_SCA
	if(!ctx->masked || _cmac_finish_masked(ctx, tag) != TRUE) {
		_cmac_kill(ctx);
		return(0);
	}
#else
	if(_cmac_finish_plain(ctx, tag) != TRUE) {
		_cmac_kill(ctx);
		return(0);
	}
#endif
	_cmac_kill(ctx);
	return(MP_CRYPTO_CMAC_SIZE);
}

void mp_crypto_cmac_free(mp_crypto_cmac_t *ctx) {
	_cmac_kill(ctx);
}

unsigned int mp_crypto_cmac(const void *key, unsigned int keylen, const void *data, unsigned int size, uint8_t *tag) {
	mp_crypto_cmac_t ctx;
	unsigned int n;

	if(!tag)
		return(0);
	if(size && !data)
		return(0);
	if(mp_crypto_cmac_init(&ctx, key, keylen) != TRUE)
		return(0);
	mp_crypto_cmac_update(&ctx, data, size);
	n = mp_crypto_cmac_final(&ctx, tag);
	if(n != MP_CRYPTO_CMAC_SIZE)
		mp_crypto_wipe(tag, MP_CRYPTO_CMAC_SIZE);
	return(n);
}

/**@}*/

#endif
