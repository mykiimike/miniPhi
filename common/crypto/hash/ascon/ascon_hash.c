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

#if defined(SUPPORT_COMMON_CRYPTO_HASH_ASCON) && !defined(_MP_COMMON_CRYPTO_ASCON_HASH_C)
#define _MP_COMMON_CRYPTO_ASCON_HASH_C

#include "ascon_hash.h"
#include "../../permutation/ascon/asconp.h"
#include <crypto/ct.h>
#include <stddef.h>
#include <stdint.h>
#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonAsconHash Ascon hash and XOF

@ingroup mpCommon

@brief Sponge modes of SP 800-232 section 5

Public bytes are absorbed into a clear state. The first non-zero squeeze
applies pad10* (a 1 bit, then zeros) and Ascon-p[12]. Further squeezes
take the next little-endian bytes of word 0 and permute only when that
word is exhausted. The digest is the published output.

A *_secret call splits that state before the message. Customization bytes
and message bytes are xored in under a fresh mask. The permutation is
mp_crypto_ascon_permute_shares. The opened bytes are the digest only.

@{
*/

#define _ASCON_KIND_HASH 1u
#define _ASCON_KIND_XOF 2u
#define _ASCON_KIND_CXOF 3u
#define _ASCON_ABSORB 0u
#define _ASCON_SQUEEZE 1u
#define _ASCON_DEAD 2u

static int _ascon_big(uint64_t n) {
#if SIZE_MAX < UINT64_MAX
	return(n > (uint64_t)SIZE_MAX);
#else
	(void)n;
	return(0);
#endif
}

static void _ascon_init_iv(mp_crypto_ascon_hash_t *ctx, uint64_t iv, uint8_t kind) {
	mp_crypto_wipe(ctx, sizeof(*ctx));
	ctx->phase = _ASCON_DEAD;
	ctx->s[0] = iv;
	if(mp_crypto_ascon_permute(ctx->s, MP_CRYPTO_ASCON_HASH_ROUNDS) != TRUE)
		return;
	ctx->kind = kind;
	ctx->phase = _ASCON_ABSORB;
}

void mp_crypto_ascon_hash_clear(mp_crypto_ascon_hash_t *ctx) {
	if(!ctx)
		return;
	mp_crypto_wipe(ctx, sizeof(*ctx));
	ctx->phase = _ASCON_DEAD;
}

void mp_crypto_ascon_hash256_init(mp_crypto_ascon_hash_t *ctx) {
	if(ctx)
		_ascon_init_iv(ctx, MP_CRYPTO_ASCON_HASH256_IV, _ASCON_KIND_HASH);
}

void mp_crypto_ascon_xof128_init(mp_crypto_ascon_hash_t *ctx) {
	if(ctx)
		_ascon_init_iv(ctx, MP_CRYPTO_ASCON_XOF128_IV, _ASCON_KIND_XOF);
}

static mp_ret_t _ascon_absorb(mp_crypto_ascon_hash_t *ctx, uint8_t kind, const void *data, uint64_t len) {
	const uint8_t *p = data;

	if(!ctx || ctx->kind != kind || ctx->phase != _ASCON_ABSORB)
		return(FALSE);
	if(len && !data)
		return(FALSE);
	if(_ascon_big(len))
		return(FALSE);
	while(len) {
		unsigned int room = MP_CRYPTO_ASCON_HASH_RATE - ctx->used;
		unsigned int n = (len < room) ? (unsigned int)len : room;
		unsigned int i;

		for(i = 0; i < n; i++)
			ctx->buf[ctx->used + i] = p[i];
		ctx->used = (uint8_t)(ctx->used + n);
		p += n;
		len -= n;
		if(ctx->used == MP_CRYPTO_ASCON_HASH_RATE) {
			ctx->s[0] ^= mp_crypto_ascon_le(ctx->buf, MP_CRYPTO_ASCON_HASH_RATE);
			if(mp_crypto_ascon_permute(ctx->s, MP_CRYPTO_ASCON_HASH_ROUNDS) != TRUE) {
				mp_crypto_ascon_hash_clear(ctx);
				return(FALSE);
			}
			ctx->used = 0;
			mp_crypto_wipe(ctx->buf, sizeof(ctx->buf));
		}
	}
	return(TRUE);
}

/* pad10* on the buffered tail, including an empty tail, then p[12]. */
static mp_ret_t _ascon_pad(mp_crypto_ascon_hash_t *ctx) {
	uint64_t w = mp_crypto_ascon_le(ctx->buf, ctx->used);

	w ^= UINT64_C(1) << (ctx->used << 3);
	ctx->s[0] ^= w;
	ctx->used = 0;
	mp_crypto_wipe(ctx->buf, sizeof(ctx->buf));
	mp_crypto_wipe(&w, sizeof(w));
	if(mp_crypto_ascon_permute(ctx->s, MP_CRYPTO_ASCON_HASH_ROUNDS) != TRUE) {
		mp_crypto_ascon_hash_clear(ctx);
		return(FALSE);
	}
	return(TRUE);
}

static mp_ret_t _ascon_squeeze(mp_crypto_ascon_hash_t *ctx, uint8_t kind, uint8_t *out, uint64_t len) {
	if(!ctx || ctx->kind != kind || ctx->phase == _ASCON_DEAD)
		return(FALSE);
	if(len && !out)
		return(FALSE);
	if(_ascon_big(len))
		return(FALSE);
	if(!len)
		return(TRUE);
	if(ctx->phase == _ASCON_ABSORB) {
		if(_ascon_pad(ctx) != TRUE)
			return(FALSE);
		ctx->phase = _ASCON_SQUEEZE;
		ctx->used = 0;
	}
	while(len) {
		unsigned int room;
		unsigned int n;

		if(ctx->used == MP_CRYPTO_ASCON_HASH_RATE) {
			if(mp_crypto_ascon_permute(ctx->s, MP_CRYPTO_ASCON_HASH_ROUNDS) != TRUE) {
				mp_crypto_ascon_hash_clear(ctx);
				return(FALSE);
			}
			ctx->used = 0;
		}
		room = MP_CRYPTO_ASCON_HASH_RATE - ctx->used;
		n = (len < room) ? (unsigned int)len : room;
		mp_crypto_ascon_le_put(out, n, ctx->s[0] >> (ctx->used << 3));
		ctx->used = (uint8_t)(ctx->used + n);
		out += n;
		len -= n;
	}
	return(TRUE);
}

mp_ret_t mp_crypto_ascon_hash256_update(mp_crypto_ascon_hash_t *ctx, const void *data, uint64_t len) {
	return(_ascon_absorb(ctx, _ASCON_KIND_HASH, data, len));
}

mp_ret_t mp_crypto_ascon_hash256_final(mp_crypto_ascon_hash_t *ctx, uint8_t out[MP_CRYPTO_ASCON_HASH256_LEN]) {
	if(!ctx || ctx->kind != _ASCON_KIND_HASH || ctx->phase != _ASCON_ABSORB || !out)
		return(FALSE);
	if(_ascon_squeeze(ctx, _ASCON_KIND_HASH, out, MP_CRYPTO_ASCON_HASH256_LEN) != TRUE)
		return(FALSE);
	mp_ct_public_mem(out, MP_CRYPTO_ASCON_HASH256_LEN);
	mp_crypto_ascon_hash_clear(ctx);
	return(TRUE);
}

mp_ret_t mp_crypto_ascon_hash256(const void *data, uint64_t len, uint8_t out[MP_CRYPTO_ASCON_HASH256_LEN]) {
	mp_crypto_ascon_hash_t ctx;
	mp_ret_t ok;

	if(!out || (len && !data))
		return(FALSE);
	mp_crypto_ascon_hash256_init(&ctx);
	ok = mp_crypto_ascon_hash256_update(&ctx, data, len);
	if(ok == TRUE)
		ok = mp_crypto_ascon_hash256_final(&ctx, out);
	mp_crypto_ascon_hash_clear(&ctx);
	return(ok);
}

mp_ret_t mp_crypto_ascon_xof128_absorb(mp_crypto_ascon_hash_t *ctx, const void *data, uint64_t len) {
	return(_ascon_absorb(ctx, _ASCON_KIND_XOF, data, len));
}

mp_ret_t mp_crypto_ascon_xof128_squeeze(mp_crypto_ascon_hash_t *ctx, uint8_t *out, uint64_t len) {
	mp_ret_t ok = _ascon_squeeze(ctx, _ASCON_KIND_XOF, out, len);

	if(ok == TRUE && len && out)
		mp_ct_public_mem(out, (size_t)len);
	return(ok);
}

mp_ret_t mp_crypto_ascon_xof128(const void *data, uint64_t datalen, uint8_t *out, uint64_t len) {
	mp_crypto_ascon_hash_t ctx;
	mp_ret_t ok;

	if(!len || !out || (datalen && !data))
		return(FALSE);
	mp_crypto_ascon_xof128_init(&ctx);
	ok = mp_crypto_ascon_xof128_absorb(&ctx, data, datalen);
	if(ok == TRUE)
		ok = mp_crypto_ascon_xof128_squeeze(&ctx, out, len);
	mp_crypto_ascon_hash_clear(&ctx);
	return(ok);
}

mp_ret_t mp_crypto_ascon_cxof128_init(mp_crypto_ascon_hash_t *ctx, const void *z, unsigned int zlen) {
	if(!ctx)
		return(FALSE);
	mp_crypto_wipe(ctx, sizeof(*ctx));
	ctx->phase = _ASCON_DEAD;
	if(zlen > MP_CRYPTO_ASCON_CXOF128_Z_MAX || (zlen && !z))
		return(FALSE);
	ctx->s[0] = MP_CRYPTO_ASCON_CXOF128_IV;
	if(mp_crypto_ascon_permute(ctx->s, MP_CRYPTO_ASCON_HASH_ROUNDS) != TRUE)
		return(FALSE);
	ctx->s[0] ^= (uint64_t)zlen << 3;
	if(mp_crypto_ascon_permute(ctx->s, MP_CRYPTO_ASCON_HASH_ROUNDS) != TRUE) {
		mp_crypto_ascon_hash_clear(ctx);
		return(FALSE);
	}
	ctx->kind = _ASCON_KIND_CXOF;
	ctx->phase = _ASCON_ABSORB;
	if(_ascon_absorb(ctx, _ASCON_KIND_CXOF, z, zlen) != TRUE)
		return(FALSE);
	if(_ascon_pad(ctx) != TRUE)
		return(FALSE);
	ctx->phase = _ASCON_ABSORB;
	ctx->used = 0;
	return(TRUE);
}

mp_ret_t mp_crypto_ascon_cxof128_absorb(mp_crypto_ascon_hash_t *ctx, const void *data, uint64_t len) {
	return(_ascon_absorb(ctx, _ASCON_KIND_CXOF, data, len));
}

mp_ret_t mp_crypto_ascon_cxof128_squeeze(mp_crypto_ascon_hash_t *ctx, uint8_t *out, uint64_t len) {
	mp_ret_t ok = _ascon_squeeze(ctx, _ASCON_KIND_CXOF, out, len);

	if(ok == TRUE && len && out)
		mp_ct_public_mem(out, (size_t)len);
	return(ok);
}

mp_ret_t mp_crypto_ascon_cxof128(const void *z, unsigned int zlen, const void *data, uint64_t datalen, uint8_t *out, uint64_t len) {
	mp_crypto_ascon_hash_t ctx;
	mp_ret_t ok;

	if(!len || !out || (datalen && !data))
		return(FALSE);
	if(mp_crypto_ascon_cxof128_init(&ctx, z, zlen) != TRUE)
		return(FALSE);
	ok = mp_crypto_ascon_cxof128_absorb(&ctx, data, datalen);
	if(ok == TRUE)
		ok = mp_crypto_ascon_cxof128_squeeze(&ctx, out, len);
	mp_crypto_ascon_hash_clear(&ctx);
	return(ok);
}

#ifdef MP_CRYPTO_SCA

static void _ascon_split(mp_crypto_mask_rng_t *rng, uint64_t sh[2], uint64_t v) {
	uint64_t r = ((uint64_t)mp_crypto_mask_word(rng) << 32) | mp_crypto_mask_word(rng);

	sh[0] = mp_ct_barrier64(v ^ r);
	sh[1] = r;
	mp_crypto_wipe(&r, sizeof(r));
	mp_crypto_wipe(&v, sizeof(v));
}

static mp_ret_t _ascon_secret_byte(mp_crypto_mask_rng_t *rng, uint64_t sh[5][2], unsigned int *used, uint8_t b) {
	uint64_t r = ((uint64_t)mp_crypto_mask_word(rng) << 32) | mp_crypto_mask_word(rng);
	uint64_t v = (uint64_t)b << (*used << 3);

	sh[0][0] = mp_ct_barrier64(sh[0][0] ^ v ^ r);
	sh[0][1] = mp_ct_barrier64(sh[0][1] ^ r);
	mp_crypto_wipe(&r, sizeof(r));
	mp_crypto_wipe(&v, sizeof(v));
	(*used)++;
	if(*used == MP_CRYPTO_ASCON_HASH_RATE) {
		*used = 0;
		return(mp_crypto_ascon_permute_shares(rng, sh, MP_CRYPTO_ASCON_HASH_ROUNDS));
	}
	return(TRUE);
}

static mp_ret_t _ascon_secret_pad(mp_crypto_mask_rng_t *rng, uint64_t sh[5][2], unsigned int *used) {
	sh[0][0] = mp_ct_barrier64(sh[0][0] ^ (UINT64_C(1) << (*used << 3)));
	*used = 0;
	return(mp_crypto_ascon_permute_shares(rng, sh, MP_CRYPTO_ASCON_HASH_ROUNDS));
}

static mp_ret_t _ascon_secret_bytes(mp_crypto_mask_rng_t *rng, uint64_t sh[5][2], unsigned int *used, const uint8_t *p, uint64_t len) {
	while(len) {
		if(_ascon_secret_byte(rng, sh, used, *p) != TRUE)
			return(FALSE);
		p++;
		len--;
	}
	return(TRUE);
}

static uint8_t _ascon_open_byte(uint64_t lane[2], unsigned int off) {
	uint64_t w = mp_ct_barrier64(lane[0] ^ lane[1]);
	uint8_t b = (uint8_t)(w >> (off << 3));

	mp_crypto_wipe(&w, sizeof(w));
	return(b);
}

static mp_ret_t _ascon_secret(uint64_t iv, int custom, const uint8_t *z, unsigned int zlen, const uint8_t *msg, uint64_t msglen, uint8_t *out, uint64_t outlen) {
	mp_crypto_mask_rng_t rng;
	uint64_t pub[5];
	uint64_t sh[5][2];
	unsigned int used = 0;
	unsigned int i;
	uint64_t n;
	int started = 0;
	mp_ret_t ok = FALSE;

	if(!outlen || !out || (msglen && !msg) || (custom && zlen > MP_CRYPTO_ASCON_CXOF128_Z_MAX) || (zlen && !z))
		return(FALSE);
	if(_ascon_big(msglen) || _ascon_big(outlen))
		return(FALSE);
	mp_crypto_wipe(pub, sizeof(pub));
	pub[0] = iv;
	if(mp_crypto_ascon_permute(pub, MP_CRYPTO_ASCON_HASH_ROUNDS) != TRUE)
		return(FALSE);
	if(mp_crypto_mask_start(&rng) != TRUE) {
		mp_crypto_wipe(pub, sizeof(pub));
		return(FALSE);
	}
	started = 1;
	for(i = 0; i < 5u; i++)
		_ascon_split(&rng, sh[i], pub[i]);
	mp_crypto_wipe(pub, sizeof(pub));
	if(custom) {
		sh[0][0] = mp_ct_barrier64(sh[0][0] ^ ((uint64_t)zlen << 3));
		if(mp_crypto_ascon_permute_shares(&rng, sh, MP_CRYPTO_ASCON_HASH_ROUNDS) != TRUE)
			goto done;
		if(_ascon_secret_bytes(&rng, sh, &used, z, zlen) != TRUE)
			goto done;
		if(_ascon_secret_pad(&rng, sh, &used) != TRUE)
			goto done;
	}
	if(_ascon_secret_bytes(&rng, sh, &used, msg, msglen) != TRUE)
		goto done;
	if(_ascon_secret_pad(&rng, sh, &used) != TRUE)
		goto done;
	for(n = 0; n < outlen; n++) {
		if(used == MP_CRYPTO_ASCON_HASH_RATE) {
			if(mp_crypto_ascon_permute_shares(&rng, sh, MP_CRYPTO_ASCON_HASH_ROUNDS) != TRUE) {
				mp_crypto_wipe(out, (size_t)outlen);
				goto done;
			}
			used = 0;
		}
		out[n] = _ascon_open_byte(sh[0], used);
		used++;
	}
	mp_ct_public_mem(out, (size_t)outlen);
	ok = TRUE;
done:
	if(started)
		mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(sh, sizeof(sh));
	mp_crypto_wipe(pub, sizeof(pub));
	return(ok);
}

mp_ret_t mp_crypto_ascon_hash256_secret(const void *data, uint64_t len, uint8_t out[MP_CRYPTO_ASCON_HASH256_LEN]) {
	return(_ascon_secret(MP_CRYPTO_ASCON_HASH256_IV, 0, NULL, 0, data, len, out, MP_CRYPTO_ASCON_HASH256_LEN));
}

mp_ret_t mp_crypto_ascon_xof128_secret(const void *data, uint64_t datalen, uint8_t *out, uint64_t len) {
	return(_ascon_secret(MP_CRYPTO_ASCON_XOF128_IV, 0, NULL, 0, data, datalen, out, len));
}

mp_ret_t mp_crypto_ascon_cxof128_secret(const void *z, unsigned int zlen, const void *data, uint64_t datalen, uint8_t *out, uint64_t len) {
	return(_ascon_secret(MP_CRYPTO_ASCON_CXOF128_IV, 1, z, zlen, data, datalen, out, len));
}

#endif

/** @} */

#endif
