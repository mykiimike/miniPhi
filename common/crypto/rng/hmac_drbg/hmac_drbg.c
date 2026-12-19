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

#ifdef SUPPORT_COMMON_CRYPTO_RNG_HMAC_DRBG

#include <crypto/ct.h>

/**
@defgroup mpCommonHmacDrbg HMAC-DRBG

@ingroup mpCommon

@brief HMAC_DRBG (NIST SP 800-90A section 10.1.2)

K and V are the digest size of the hash. The seed material is the
concatenation of the entropy, the nonce and the personalization string,
fed to HMAC without ever sitting in one buffer. A NULL entropy pointer
reads the HSM when that module is in the build: one digest of entropy,
and half a digest of nonce when the caller passed none. A build without
the accelerator prints and returns FALSE. An entropy buffer is a
deterministic seed.

NIST SP 800-90A approves this for SHA-1, SHA-256, SHA-384 and SHA-512.
Another hash of the build runs the same steps and is not a NIST DRBG.
Prediction resistance is not provided: generate does not draw entropy.
The reseed counter stops at MP_CRYPTO_HMAC_DRBG_RESEED, below the NIST
limit of 2^48, and a later generate fails until reseed.

@{
*/

struct _mp_crypto_hmac_drbg_span {
	const uint8_t *data;
	unsigned int size;
};

/* a length with no pointer is a caller error; a pointer with length 0 is empty */
static int _mp_crypto_hmac_drbg_span_ok(const void *data, unsigned int size) {
	return(size == 0 || data != NULL);
}

/* NULL entropy is the HSM. Without the accelerator the call is a programming error. */
static mp_ret_t _mp_crypto_hmac_drbg_hsm(uint8_t *out, unsigned int size) {
#ifdef SUPPORT_COMMON_CRYPTO_RNG_HSM
	return(mp_crypto_hsm_entropy(out, size));
#else
	static mp_bool_t said;

	(void)out;
	(void)size;
	if(__atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO) {
		mp_printk("HMAC-DRBG: this build has no HSM accelerator");
	}
	return(FALSE);
#endif
}

#ifdef MP_CRYPTO_SCA
/* HMAC(key, V || extra || spans) on the plain hash. Masked HMAC draws its
 * masks from mp_crypto_rng_bytes(), which is this generator: it would call
 * itself, and fail before the first seed. The key is one digest, shorter
 * than the block, so it is never hashed first. */
static void _mp_crypto_hmac_drbg_mac(mp_crypto_hmac_drbg_t *ctx, const uint8_t *extra, const struct _mp_crypto_hmac_drbg_span *span, int count, uint8_t *out) {
	const mp_crypto_hash_algo_t *algo = ctx->algo;
	uint8_t pad[MP_CRYPTO_HASH_BLOCK_MAX];
	uint8_t inner[MP_CRYPTO_HASH_SIZE_MAX];
	mp_crypto_hash_t h;
	unsigned int i;
	int n;

	memset(pad, 0x36, algo->block);
	for(i = 0; i < algo->size; i++)
		pad[i] ^= ctx->key[i];
	mp_crypto_hash_init(&h, algo->name);
	mp_crypto_hash_update(&h, pad, algo->block);
	mp_crypto_hash_update(&h, ctx->v, algo->size);
	if(extra)
		mp_crypto_hash_update(&h, extra, 1);
	for(n = 0; n < count; n++)
		if(span[n].size)
			mp_crypto_hash_update(&h, span[n].data, span[n].size);
	mp_crypto_hash_digest(&h, inner);
	for(i = 0; i < algo->block; i++)
		pad[i] ^= 0x36 ^ 0x5c;
	mp_crypto_hash_init(&h, algo->name);
	mp_crypto_hash_update(&h, pad, algo->block);
	mp_crypto_hash_update(&h, inner, algo->size);
	mp_crypto_hash_digest(&h, out);
	mp_crypto_wipe(pad, sizeof(pad));
	mp_crypto_wipe(inner, sizeof(inner));
}
#else
/* HMAC(key, V || extra || spans); extra is the 0x00 or 0x01 byte, or nothing */
static void _mp_crypto_hmac_drbg_mac(mp_crypto_hmac_drbg_t *ctx, const uint8_t *extra, const struct _mp_crypto_hmac_drbg_span *span, int count, uint8_t *out) {
	mp_crypto_hmac_t hmac;
	int n;

	mp_crypto_hmac_init(&hmac, ctx->algo->name, ctx->key, ctx->algo->size);
	mp_crypto_hmac_update(&hmac, ctx->v, ctx->algo->size);
	if(extra)
		mp_crypto_hmac_update(&hmac, extra, 1);
	for(n = 0; n < count; n++)
		if(span[n].size)
			mp_crypto_hmac_update(&hmac, span[n].data, span[n].size);
	mp_crypto_hmac_final(&hmac, out);
}
#endif

/* NIST HMAC_DRBG_Update. No span, or only empty ones, is provided_data = Null: the 0x01 step is skipped */
static void _mp_crypto_hmac_drbg_update(mp_crypto_hmac_drbg_t *ctx, const struct _mp_crypto_hmac_drbg_span *span, int count) {
	uint8_t sep;
	int n, any;

	any = 0;
	for(n = 0; n < count; n++)
		if(span[n].size)
			any = 1;

	sep = 0x00;
	_mp_crypto_hmac_drbg_mac(ctx, &sep, any ? span : NULL, any ? count : 0, ctx->key);
	_mp_crypto_hmac_drbg_mac(ctx, NULL, NULL, 0, ctx->v);
	if(!any)
		return;
	sep = 0x01;
	_mp_crypto_hmac_drbg_mac(ctx, &sep, span, count, ctx->key);
	_mp_crypto_hmac_drbg_mac(ctx, NULL, NULL, 0, ctx->v);
}

/**
 * @brief Seed a generator
 *
 * @param[in] ctx Context, owned by the caller
 * @param[in] hash Name of a hash whose digest fits its HMAC block
 * @param[in] entropy Entropy bytes, or NULL to read the HSM
 * @param[in] entropylen Entropy length; 0 with a NULL pointer reads the HSM
 * @param[in] nonce Nonce, or NULL. With a NULL entropy pointer, a NULL nonce is also read from the HSM
 * @param[in] noncelen Nonce length
 * @param[in] personal Personalization string, or NULL
 * @param[in] personlen Personalization length
 * @return FALSE when the build does not carry hash, the HSM is absent or returned nothing, or a supplied entropy is empty
 */
mp_ret_t mp_crypto_hmac_drbg_init(mp_crypto_hmac_drbg_t *ctx, const char *hash, const void *entropy, unsigned int entropylen, const void *nonce, unsigned int noncelen, const void *personal, unsigned int personlen) {
	const mp_crypto_hash_algo_t *algo;
	struct _mp_crypto_hmac_drbg_span span[3];
	uint8_t drawn_entropy[MP_CRYPTO_HASH_SIZE_MAX];
	uint8_t drawn_nonce[MP_CRYPTO_HASH_SIZE_MAX];
	unsigned int drawn_elen = 0;
	unsigned int drawn_nlen = 0;

	mp_crypto_wipe(ctx, sizeof(*ctx));
	algo = mp_crypto_hash_find(hash);
	if(!algo || algo->size > algo->block || algo->block > MP_CRYPTO_HASH_BLOCK_MAX ||
		!_mp_crypto_hmac_drbg_span_ok(entropy, entropylen) || !_mp_crypto_hmac_drbg_span_ok(nonce, noncelen) ||
		!_mp_crypto_hmac_drbg_span_ok(personal, personlen))
		return(FALSE);
	if(!entropy) {
		if(entropylen)
			return(FALSE);
		drawn_elen = algo->size;
		if(_mp_crypto_hmac_drbg_hsm(drawn_entropy, drawn_elen) != TRUE)
			return(FALSE);
		entropy = drawn_entropy;
		entropylen = drawn_elen;
		if(!nonce) {
			drawn_nlen = algo->size >> 1;
			if(!drawn_nlen)
				drawn_nlen = algo->size;
			if(_mp_crypto_hmac_drbg_hsm(drawn_nonce, drawn_nlen) != TRUE) {
				mp_crypto_wipe(drawn_entropy, drawn_elen);
				return(FALSE);
			}
			nonce = drawn_nonce;
			noncelen = drawn_nlen;
		}
	}
	else if(!entropylen)
		return(FALSE);

	ctx->algo = algo;
	memset(ctx->key, 0x00, algo->size);
	memset(ctx->v, 0x01, algo->size);
	span[0].data = entropy;
	span[0].size = entropylen;
	span[1].data = nonce;
	span[1].size = nonce ? noncelen : 0;
	span[2].data = personal;
	span[2].size = personal ? personlen : 0;
	_mp_crypto_hmac_drbg_update(ctx, span, 3);
	ctx->reseed = 1;
	if(drawn_elen)
		mp_crypto_wipe(drawn_entropy, drawn_elen);
	if(drawn_nlen)
		mp_crypto_wipe(drawn_nonce, drawn_nlen);
	return(TRUE);
}

/**
 * @brief Mix new entropy in
 *
 * @param[in] ctx Context
 * @param[in] entropy Entropy bytes, or NULL to read the HSM
 * @param[in] entropylen Entropy length; 0 with a NULL pointer reads the HSM
 * @param[in] additional Extra bytes, or NULL
 * @param[in] addlen Extra length
 * @return FALSE when ctx is not started, the HSM is absent or returned nothing, or a supplied entropy is empty; ctx is unchanged
 */
mp_ret_t mp_crypto_hmac_drbg_reseed(mp_crypto_hmac_drbg_t *ctx, const void *entropy, unsigned int entropylen, const void *additional, unsigned int addlen) {
	struct _mp_crypto_hmac_drbg_span span[2];
	uint8_t drawn[MP_CRYPTO_HASH_SIZE_MAX];
	unsigned int drawn_len = 0;

	if(!ctx->algo || !_mp_crypto_hmac_drbg_span_ok(entropy, entropylen) || !_mp_crypto_hmac_drbg_span_ok(additional, addlen))
		return(FALSE);
	if(!entropy) {
		if(entropylen)
			return(FALSE);
		drawn_len = ctx->algo->size;
		if(_mp_crypto_hmac_drbg_hsm(drawn, drawn_len) != TRUE)
			return(FALSE);
		entropy = drawn;
		entropylen = drawn_len;
	}
	else if(!entropylen)
		return(FALSE);
	span[0].data = entropy;
	span[0].size = entropylen;
	span[1].data = additional;
	span[1].size = additional ? addlen : 0;
	_mp_crypto_hmac_drbg_update(ctx, span, 2);
	ctx->reseed = 1;
	if(drawn_len)
		mp_crypto_wipe(drawn, drawn_len);
	return(TRUE);
}

/**
 * @brief Draw random bytes and optionally capture the unconsumed tail
 *
 * @param[in] ctx Context
 * @param[out] out Buffer of size bytes
 * @param[in] size 1 to MP_CRYPTO_HMAC_DRBG_MAX
 * @param[in] additional Extra bytes mixed in, or NULL
 * @param[in] addlen Extra length
 * @param[out] tail Tail of the last V before the final Update, or NULL
 * @param[out] tail_len Tail length, or NULL; zero when no tail is returned
 * @return FALSE when a reseed is due or the request is empty; out is unchanged
 */
mp_ret_t mp_crypto_hmac_drbg_generate_ex(mp_crypto_hmac_drbg_t *ctx, void *out, unsigned int size, const void *additional, unsigned int addlen, uint8_t *tail, unsigned int *tail_len) {
	struct _mp_crypto_hmac_drbg_span span;
	uint8_t *bytes = out;
	unsigned int n;

	if(tail_len)
		*tail_len = 0;
	if((tail && !tail_len) || (!tail && tail_len))
		return(FALSE);
	if(!ctx->algo || !out || !size || size > MP_CRYPTO_HMAC_DRBG_MAX || !_mp_crypto_hmac_drbg_span_ok(additional, addlen))
		return(FALSE);
	if(ctx->reseed > MP_CRYPTO_HMAC_DRBG_RESEED)
		return(FALSE);

	span.data = additional;
	span.size = additional ? addlen : 0;
	if(span.size)
		_mp_crypto_hmac_drbg_update(ctx, &span, 1);

	while(size) {
		_mp_crypto_hmac_drbg_mac(ctx, NULL, NULL, 0, ctx->v);
		n = size < ctx->algo->size ? size : ctx->algo->size;
		memcpy(bytes, ctx->v, n);
		bytes += n;
		size -= n;
		if(size == 0 && tail && n < ctx->algo->size) {
			*tail_len = ctx->algo->size - n;
			memcpy(tail, ctx->v + n, *tail_len);
		}
	}

	_mp_crypto_hmac_drbg_update(ctx, &span, span.size ? 1 : 0);
	ctx->reseed++;
	return(TRUE);
}

mp_ret_t mp_crypto_hmac_drbg_generate(mp_crypto_hmac_drbg_t *ctx, void *out, unsigned int size, const void *additional, unsigned int addlen) {
	return(mp_crypto_hmac_drbg_generate_ex(ctx, out, size, additional, addlen, NULL, NULL));
}

/**
 * @brief Drop a generator
 *
 * Wipes the context. Safe on a context already freed.
 *
 * @param[in] ctx Context
 */
void mp_crypto_hmac_drbg_free(mp_crypto_hmac_drbg_t *ctx) {
	mp_crypto_wipe(ctx, sizeof(*ctx));
}

/**@}*/

#endif
