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
#ifdef SUPPORT_COMMON_CRYPTO_MAC_HMAC

#ifndef _HAVE_MP_COMMON_HMAC_H
	#define _HAVE_MP_COMMON_HMAC_H

	#include <stdint.h>

	/* the arch header defines mp_arch_hmac_t, the state of one hardware MAC */
	#ifdef MP_ARCH_HMAC
		#include <arch/hmac.h>
	#endif
	#ifdef SUPPORT_COMMON_CRYPTO_FUSE
		#include <crypto/fuse.h>
	#else
		#ifndef _HAVE_MP_FUSE_T
			#define _HAVE_MP_FUSE_T
			typedef struct mp_crypto_fuse_s mp_crypto_fuse_t;
		#endif
	#endif
	#ifdef MP_CRYPTO_SCA
		#include <crypto/mask.h>
	#endif

	/**
	 * @defgroup mpCommonHmac
	 * @{
	 */

	/** the largest tag: the largest digest */
	#define MP_CRYPTO_HMAC_SIZE_MAX MP_CRYPTO_HASH_SIZE_MAX

	typedef struct mp_crypto_hmac_s mp_crypto_hmac_t;

	struct mp_crypto_hmac_s {
		/** NULL before init and after final */
		const mp_crypto_hash_algo_t *algo;

	#ifdef MP_CRYPTO_SCA
		/** 1 SHA-1, 2 SHA-256, 3 SHA-384, 4 SHA-512; 0 when this context is not masked */
		uint8_t kind;

		/** inner hash after key ^ ipad, Boolean shares */
		union {
			mp_crypto_mask_sha1_t sha1;
			mp_crypto_mask_sha256_t sha256;
			mp_crypto_mask_sha512_t sha512;
		} in;

		/** key ^ opad, two shares of one block */
		uint8_t outer[2][MP_CRYPTO_HASH_BLOCK_MAX];
	#else
		/** runs over key ^ ipad, then the message */
		mp_crypto_hash_t inner;

		/** key ^ opad, one block of algo */
		uint8_t outer[MP_CRYPTO_HASH_BLOCK_MAX];
	#endif

	#ifdef MP_ARCH_HMAC
		mp_bool_t onHardware;
		mp_arch_hmac_t hw;
	#endif
	#ifdef MP_ARCH_FUSE
		/** generation of the fuse MAC, 0 when this context holds a key in RAM */
		uint8_t fuse_gen;
	#endif
	};

	/** @} */

	/** hash is a name of HASH, "SHA256"; FALSE when the build does not carry it, or under MP_CRYPTO_SCA when the generator has no entropy or the hash is not SHA-1, SHA-256, SHA-384 or SHA-512 */
	mp_ret_t mp_crypto_hmac_init(mp_crypto_hmac_t *ctx, const char *hash, const void *key, unsigned int keylen);
	#ifdef MP_CRYPTO_SCA
		/**
		 * Same as mp_crypto_hmac_init(). key1 NULL means key0 is raw key bytes, masked
		 * inside. A key that is already two shares is refreshed in place.
		 */
		mp_ret_t mp_crypto_hmac_init_shares(mp_crypto_hmac_t *ctx, const char *hash, uint8_t *key0, uint8_t *key1, unsigned int keylen);
	#endif
	/**
	 * Same as mp_crypto_hmac_init() with the key in an eFuse slot of role MP_CRYPTO_FUSE_HMAC.
	 * SHA-256 only. FALSE when the build has no fuse block, the slot refuses, or hash is not SHA-256.
	 */
	mp_ret_t mp_crypto_hmac_init_fuse(mp_crypto_hmac_t *ctx, const char *hash, const mp_crypto_fuse_t *fuse);
	void mp_crypto_hmac_update(mp_crypto_hmac_t *ctx, const void *data, unsigned int size);
	#ifdef MP_CRYPTO_SCA
		/**
		 * Message shares. in1 NULL means the bytes are public. A generator failure
		 * wipes the context, and the following final returns 0 without writing a tag.
		 */
		void mp_crypto_hmac_update_shares(mp_crypto_hmac_t *ctx, const uint8_t *in0, const uint8_t *in1, unsigned int size);
		/** Secret message bytes. Masked inside; data is not modified. Same failure rule as update_shares. */
		void mp_crypto_hmac_update_secret(mp_crypto_hmac_t *ctx, const void *data, unsigned int size);
	#endif
	/** writes the tag, the digest size of the hash, and returns that size; wipes the context. Under MP_CRYPTO_SCA returns 0 and writes nothing when the generator has no entropy. */
	unsigned int mp_crypto_hmac_final(mp_crypto_hmac_t *ctx, uint8_t *tag);
	#ifdef MP_CRYPTO_SCA
		/**
		 * End a MAC into two shares. out1 NULL unmasks into out0: the tag is public.
		 * HKDF passes both buffers so the PRK stays shared. Returns 0 and writes
		 * nothing when the context is dead or the generator has no entropy.
		 */
		unsigned int mp_crypto_hmac_final_shares(mp_crypto_hmac_t *ctx, uint8_t *out0, uint8_t *out1);
	#endif
	/** wipes a context that will not reach mp_crypto_hmac_final() */
	void mp_crypto_hmac_free(mp_crypto_hmac_t *ctx);
	/** one shot; 0 when the build does not carry hash */
	unsigned int mp_crypto_hmac(const char *hash, const void *key, unsigned int keylen, const void *data, unsigned int size, uint8_t *tag);

	#if defined(SUPPORT_COMMON_CRYPTO_SELFTEST) && defined(MP_ARCH_HMAC)
		/** software MAC for the self-test; the inner hash does not take a hash accelerator */
		mp_ret_t mp_crypto_hmac_soft_init(mp_crypto_hmac_t *ctx, const char *hash, const void *key, unsigned int keylen);
		void mp_crypto_hmac_soft_update(mp_crypto_hmac_t *ctx, const void *data, unsigned int size);
		unsigned int mp_crypto_hmac_soft_final(mp_crypto_hmac_t *ctx, uint8_t *tag);
	#endif

	/* an arch with an HMAC accelerator provides these; init returns NO when it does not take that hash or the block is busy, and the context then runs in software */
	#ifdef MP_ARCH_HMAC
		mp_bool_t mp_arch_hmac_init(mp_arch_hmac_t *hw, const mp_crypto_hash_algo_t *algo, const uint8_t *key, unsigned int keylen);
		void mp_arch_hmac_update(mp_arch_hmac_t *hw, const uint8_t *data, unsigned int size);
		void mp_arch_hmac_final(mp_arch_hmac_t *hw, uint8_t *tag);
	#endif
	#ifdef MP_ARCH_FUSE
		mp_bool_t mp_arch_hmac_fuse_init(uint8_t *gen, unsigned int slot);
		void mp_arch_hmac_fuse_update(uint8_t gen, const void *data, unsigned int size);
		mp_bool_t mp_arch_hmac_fuse_final(uint8_t gen, uint8_t *tag);
		void mp_arch_hmac_fuse_drop(uint8_t gen);
		mp_bool_t mp_arch_hmac_downstream(unsigned int slot);
	#endif

#endif
#endif
