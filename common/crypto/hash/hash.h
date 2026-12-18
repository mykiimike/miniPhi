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
#ifdef SUPPORT_COMMON_CRYPTO_HASH

#ifndef _HAVE_MP_COMMON_HASH_H
	#define _HAVE_MP_COMMON_HASH_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonHash
	 * @{
	 */

	/** the largest digest any algorithm writes (SHA-512) */
	#define MP_CRYPTO_HASH_SIZE_MAX 64

	#if (defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2) || defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S)) && !defined(MP_CRYPTO_BLAKE2B)
		#define MP_CRYPTO_BLAKE2B 1
	#endif

	/** the largest block of the algorithms in the build. SHAKE's rate is 168. */
	#if defined(SUPPORT_COMMON_CRYPTO_HASH_SHAKE)
		#define MP_CRYPTO_HASH_BLOCK_MAX 168
	#elif defined(SUPPORT_COMMON_CRYPTO_HASH_SHA384) || defined(SUPPORT_COMMON_CRYPTO_HASH_SHA512) || (defined(MP_CRYPTO_BLAKE2B) && MP_CRYPTO_BLAKE2B)
		#define MP_CRYPTO_HASH_BLOCK_MAX 128
	#else
		#define MP_CRYPTO_HASH_BLOCK_MAX 64
	#endif

	typedef struct mp_crypto_hash_algo_s mp_crypto_hash_algo_t;

	/** one algorithm of the build */
	struct mp_crypto_hash_algo_s {
		/** module name, "SHA256" */
		const char *name;
		/** display name, "SHA-256" */
		const char *label;
		/** digest bytes */
		unsigned int size;
		/** block bytes */
		unsigned int block;

		void (*init)(void *ctx);
		void (*update)(void *ctx, const void *data, unsigned int size);
		void (*final)(void *ctx, uint8_t *digest);
	};

	typedef struct mp_crypto_hash_s mp_crypto_hash_t;

	struct mp_crypto_hash_s {
		/** NULL before init, after digest and after free */
		const mp_crypto_hash_algo_t *algo;

		/** as large as the largest algorithm in the build */
		union {
		#ifdef SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S
			mp_crypto_blake2s_t blake2s;
		#endif
		#if MP_CRYPTO_BLAKE2B
			mp_crypto_blake2b_t blake2b;
		#endif
		#ifdef SUPPORT_COMMON_CRYPTO_HASH_SHA1
			mp_crypto_sha1_t sha1;
		#endif
		#ifdef SUPPORT_COMMON_CRYPTO_HASH_SHA256
			mp_crypto_sha256_t sha256;
		#endif
		#ifdef SUPPORT_COMMON_CRYPTO_HASH_SHA384
			mp_crypto_sha384_t sha384;
		#endif
		#ifdef SUPPORT_COMMON_CRYPTO_HASH_SHA512
			mp_crypto_sha512_t sha512;
		#endif
		#ifdef SUPPORT_COMMON_CRYPTO_HASH_SHAKE
			mp_crypto_sha3_256_t sha3_256;
			mp_crypto_sha3_512_t sha3_512;
		#endif
		#ifdef SUPPORT_COMMON_CRYPTO_HASH_SM3
			mp_crypto_sm3_t sm3;
		#endif
		#ifdef SUPPORT_COMMON_CRYPTO_HASH_ASCON
			mp_crypto_ascon_hash_t ascon;
		#endif
			uint8_t none;
		} ctx;
	};

	/** @} */

	/** how many algorithms the build carries */
	int mp_crypto_hash_count(void);
	const mp_crypto_hash_algo_t *mp_crypto_hash_at(int index);
	/** "SHA256", "sha-256"...; NULL when the build does not carry it */
	const mp_crypto_hash_algo_t *mp_crypto_hash_find(const char *name);

	/** FALSE when name is not in the build; hash is then cleared */
	mp_ret_t mp_crypto_hash_init(mp_crypto_hash_t *hash, const char *name);
	void mp_crypto_hash_update(mp_crypto_hash_t *hash, const void *data, unsigned int size);
	/**
	 * Writes the digest, at most MP_CRYPTO_HASH_SIZE_MAX bytes, and returns its size.
	 * 0 when hash was not started, the output is invalid, or the operation fails.
	 * The context is wiped afterwards unless digest is missing or overlaps hash.
	 */
	unsigned int mp_crypto_hash_digest(mp_crypto_hash_t *hash, uint8_t *digest);
	/** wipes the context; for a hash that will not reach mp_crypto_hash_digest() */
	void mp_crypto_hash_free(mp_crypto_hash_t *hash);
	/** digest bytes of a started hash, 0 otherwise */
	unsigned int mp_crypto_hash_size(const mp_crypto_hash_t *hash);

#endif
#endif
