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

#ifdef SUPPORT_COMMON_CRYPTO_KDF_HKDF

#include <crypto/ct.h>

/**
@defgroup mpCommonHkdf HKDF

@ingroup mpCommon

@brief HKDF (RFC 5869) over any hash of the build

Extract is HMAC(salt, IKM). An empty salt is one block of zeros, HashLen
bytes. Expand is HMAC(PRK, T(i-1) || info || i) for i from 1, and the
caller keeps the first L bytes. L is a public length, at most 255 digests.
The block count is the loop itself, so the public length is not divided.
The hash name is the same one HASH accepts. With MP_CRYPTO_SCA, extract
and expand run on the masked HMAC. The IKM is masked as the message.
The one-shot call keeps the PRK in shares between the two. Extract's
PRK and the OKM are unmasked for the caller. No entropy returns 0 and
writes nothing.

@{
*/

/**
 * @brief HKDF-Extract
 * @param[in] hash A name of HASH, "SHA256" or "SHA-512"
 * @param[in] salt Salt, ignored when saltlen is 0
 * @param[in] saltlen Salt length; 0 selects HashLen zero bytes
 * @param[in] ikm Input keying material
 * @param[in] ikmlen Length of ikm
 * @param[out] prk Digest-sized pseudorandom key
 * @return The PRK length, or 0 when hash is absent or, under MP_CRYPTO_SCA, when there is no entropy
 */
#ifdef MP_CRYPTO_SCA

static void _hkdf_unmask(uint8_t *out, const uint8_t *a, const uint8_t *b, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		out[i] = (uint8_t)(mp_ct_barrier(a[i]) ^ mp_ct_barrier(b[i]));
}

static unsigned int _hkdf_extract_shares(const char *hash, const void *salt, unsigned int saltlen, const void *ikm, unsigned int ikmlen, uint8_t *prk0, uint8_t *prk1) {
	const mp_crypto_hash_algo_t *algo;
	mp_crypto_hmac_t ctx;
	uint8_t salt0[MP_CRYPTO_HASH_SIZE_MAX];
	unsigned int n;

	algo = mp_crypto_hash_find(hash);
	if(!algo || !prk0 || !prk1 || (ikmlen && !ikm) || (saltlen && !salt))
		return(0);
	if(!saltlen) {
		memset(salt0, 0, algo->size);
		salt = salt0;
		saltlen = algo->size;
	}
	if(mp_crypto_hmac_init(&ctx, hash, salt, saltlen) != TRUE) {
		mp_crypto_wipe(salt0, sizeof(salt0));
		return(0);
	}
	if(ikmlen)
		mp_crypto_hmac_update_secret(&ctx, ikm, ikmlen);
	n = mp_crypto_hmac_final_shares(&ctx, prk0, prk1);
	mp_crypto_wipe(salt0, sizeof(salt0));
	return(n);
}

static unsigned int _hkdf_expand_shares(const char *hash, uint8_t *key0, uint8_t *key1, unsigned int keylen, const void *info, unsigned int infolen, uint8_t *out, unsigned int L) {
	const mp_crypto_hash_algo_t *algo;
	mp_crypto_hmac_t ctx;
	uint8_t prev0[MP_CRYPTO_HASH_SIZE_MAX];
	uint8_t prev1[MP_CRYPTO_HASH_SIZE_MAX];
	unsigned int i, off, take;
	uint8_t counter;

	algo = mp_crypto_hash_find(hash);
	if(!algo || !key0 || !keylen || !out || !L || (infolen && !info))
		return(0);
	if(L > 255u * algo->size)
		return(0);
	off = 0;
	for(i = 1; off < L; i++) {
		counter = (uint8_t)i;
		if(key1) {
			if(mp_crypto_hmac_init_shares(&ctx, hash, key0, key1, keylen) != TRUE)
				goto fail;
		}
		else if(mp_crypto_hmac_init(&ctx, hash, key0, keylen) != TRUE)
			goto fail;
		if(i > 1)
			mp_crypto_hmac_update_shares(&ctx, prev0, prev1, algo->size);
		if(infolen)
			mp_crypto_hmac_update(&ctx, info, infolen);
		mp_crypto_hmac_update(&ctx, &counter, 1);
		if(mp_crypto_hmac_final_shares(&ctx, prev0, prev1) != algo->size)
			goto fail;
		take = algo->size;
		if(off + take > L)
			take = L - off;
		_hkdf_unmask(out + off, prev0, prev1, take);
		off += take;
	}
	mp_crypto_wipe(prev0, sizeof(prev0));
	mp_crypto_wipe(prev1, sizeof(prev1));
	return(L);
fail:
	mp_crypto_wipe(prev0, sizeof(prev0));
	mp_crypto_wipe(prev1, sizeof(prev1));
	if(off)
		mp_crypto_wipe(out, off);
	return(0);
}

unsigned int mp_crypto_hkdf_extract(const char *hash, const void *salt, unsigned int saltlen, const void *ikm, unsigned int ikmlen, uint8_t *prk) {
	uint8_t s0[MP_CRYPTO_HASH_SIZE_MAX], s1[MP_CRYPTO_HASH_SIZE_MAX];
	unsigned int n;

	n = _hkdf_extract_shares(hash, salt, saltlen, ikm, ikmlen, s0, s1);
	if(!n) {
		mp_crypto_wipe(s0, sizeof(s0));
		mp_crypto_wipe(s1, sizeof(s1));
		return(0);
	}
	_hkdf_unmask(prk, s0, s1, n);
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	return(n);
}

unsigned int mp_crypto_hkdf_expand(const char *hash, const void *prk, unsigned int prklen, const void *info, unsigned int infolen, uint8_t *out, unsigned int L) {
	return(_hkdf_expand_shares(hash, (uint8_t *)prk, NULL, prklen, info, infolen, out, L));
}

unsigned int mp_crypto_hkdf(const char *hash, const void *salt, unsigned int saltlen, const void *ikm, unsigned int ikmlen, const void *info, unsigned int infolen, uint8_t *out, unsigned int L) {
	uint8_t s0[MP_CRYPTO_HASH_SIZE_MAX], s1[MP_CRYPTO_HASH_SIZE_MAX];
	unsigned int n;

	n = _hkdf_extract_shares(hash, salt, saltlen, ikm, ikmlen, s0, s1);
	if(!n) {
		mp_crypto_wipe(s0, sizeof(s0));
		mp_crypto_wipe(s1, sizeof(s1));
		return(0);
	}
	n = _hkdf_expand_shares(hash, s0, s1, n, info, infolen, out, L);
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	return(n);
}

#else
unsigned int mp_crypto_hkdf_extract(const char *hash, const void *salt, unsigned int saltlen, const void *ikm, unsigned int ikmlen, uint8_t *prk) {
	const mp_crypto_hash_algo_t *algo;
	uint8_t salt0[MP_CRYPTO_HASH_SIZE_MAX];
	uint8_t empty = 0;
	unsigned int n;

	algo = mp_crypto_hash_find(hash);
	if(!algo || !prk || (ikmlen && !ikm) || (saltlen && !salt))
		return(0);
	if(!ikmlen)
		ikm = &empty;
	if(saltlen)
		return(mp_crypto_hmac(hash, salt, saltlen, ikm, ikmlen, prk));
	memset(salt0, 0, algo->size);
	n = mp_crypto_hmac(hash, salt0, algo->size, ikm, ikmlen, prk);
	memset(salt0, 0, sizeof(salt0));
	return(n);
}

/**
 * @brief HKDF-Expand
 * @param[in] hash A name of HASH
 * @param[in] prk Pseudorandom key, normally the extract output
 * @param[in] prklen Length of prk
 * @param[in] info Context, ignored when infolen is 0
 * @param[in] infolen Length of info
 * @param[out] out First L bytes of the expansion
 * @param[in] L Output length, from 1 to 255 digests
 * @return L, or 0 when hash is absent or L does not fit
 */
unsigned int mp_crypto_hkdf_expand(const char *hash, const void *prk, unsigned int prklen, const void *info, unsigned int infolen, uint8_t *out, unsigned int L) {
	const mp_crypto_hash_algo_t *algo;
	mp_crypto_hmac_t ctx;
	uint8_t prev[MP_CRYPTO_HASH_SIZE_MAX];
	uint8_t block[MP_CRYPTO_HASH_SIZE_MAX];
	unsigned int i, off, take;
	uint8_t counter;

	algo = mp_crypto_hash_find(hash);
	if(!algo || !prk || !prklen || !out || !L || (infolen && !info))
		return(0);
	if(L > 255u * algo->size)
		return(0);
	off = 0;
	for(i = 1; off < L; i++) {
		counter = (uint8_t)i;
		if(mp_crypto_hmac_init(&ctx, hash, prk, prklen) != TRUE) {
			mp_crypto_wipe(prev, sizeof(prev));
			mp_crypto_wipe(block, sizeof(block));
			return(0);
		}
		if(i > 1)
			mp_crypto_hmac_update(&ctx, prev, algo->size);
		if(infolen)
			mp_crypto_hmac_update(&ctx, info, infolen);
		mp_crypto_hmac_update(&ctx, &counter, 1);
		if(mp_crypto_hmac_final(&ctx, block) != algo->size) {
			mp_crypto_wipe(prev, sizeof(prev));
			mp_crypto_wipe(block, sizeof(block));
			return(0);
		}
		take = algo->size;
		if(off + take > L)
			take = L - off;
		memcpy(out + off, block, take);
		memcpy(prev, block, algo->size);
		off += take;
	}
	mp_crypto_wipe(prev, sizeof(prev));
	mp_crypto_wipe(block, sizeof(block));
	return(L);
}

/**
 * @brief Extract, then expand
 * @param[in] hash A name of HASH
 * @param[in] salt Salt, ignored when saltlen is 0
 * @param[in] saltlen Salt length
 * @param[in] ikm Input keying material
 * @param[in] ikmlen Length of ikm
 * @param[in] info Context, ignored when infolen is 0
 * @param[in] infolen Length of info
 * @param[out] out First L bytes
 * @param[in] L Output length
 * @return L, or 0
 */
unsigned int mp_crypto_hkdf(const char *hash, const void *salt, unsigned int saltlen, const void *ikm, unsigned int ikmlen, const void *info, unsigned int infolen, uint8_t *out, unsigned int L) {
	uint8_t prk[MP_CRYPTO_HASH_SIZE_MAX];
	unsigned int n;

	n = mp_crypto_hkdf_extract(hash, salt, saltlen, ikm, ikmlen, prk);
	if(!n) {
		mp_crypto_wipe(prk, sizeof(prk));
		return(0);
	}
	n = mp_crypto_hkdf_expand(hash, prk, n, info, infolen, out, L);
	mp_crypto_wipe(prk, sizeof(prk));
	return(n);
}

#endif

/**@}*/

#endif
