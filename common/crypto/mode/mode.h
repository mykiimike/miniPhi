/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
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
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */
#ifdef SUPPORT_COMMON_CRYPTO_MODE

#ifndef _HAVE_MP_COMMON_MODE_H
	#define _HAVE_MP_COMMON_MODE_H

	#include <stdint.h>

	/* cipher.h (mp_crypto_cipher_t) is included by mp.h before this header */

	/** the largest block any mode handles (matches the cipher) */
	#define MP_CRYPTO_MODE_BLOCK_MAX 16

	/** the largest IV/nonce any mode takes (GCM = 12) */
	#define MP_CRYPTO_MODE_IV_MAX 16

	/** the largest AEAD tag any mode writes (GCM = 16) */
	#define MP_CRYPTO_MODE_TAG_MAX 16

	typedef struct mp_crypto_cipher_mode_algo_s mp_crypto_cipher_mode_algo_t;
	typedef struct mp_crypto_cipher_mode_s mp_crypto_cipher_mode_t;

	/** one AEAD of the build (GCM). CBC and CTR are not in this table. */
	struct mp_crypto_cipher_mode_algo_s {
		/** module name, "GCM" */
		const char *name;
		/** display name, "GCM" */
		const char *label;
		/** nonce bytes this AEAD expects (GCM = 12) */
		unsigned int ivSize;
		/** tag bytes (GCM = 16) */
		unsigned int tagSize;

		/** FALSE when the nonce is the wrong length, the cipher is not started,
		 *  or encrypt is FALSE (GCM streaming does not decrypt) */
		mp_ret_t (*init)(mp_crypto_cipher_mode_t *m, mp_crypto_cipher_t *cipher, const void *iv, unsigned int ivlen, mp_bool_t encrypt);
		/** bytes written to out */
		unsigned int (*update)(mp_crypto_cipher_mode_t *m, const void *in, unsigned int inlen, uint8_t *out);
		/** bytes of associated data absorbed */
		unsigned int (*update_aad)(mp_crypto_cipher_mode_t *m, const void *aad, unsigned int len);
		/** bytes written to out, and the tag */
		unsigned int (*final)(mp_crypto_cipher_mode_t *m, uint8_t *out, uint8_t *tag);
		/** wipes the mode state; safe on a mode already freed */
		void (*free)(mp_crypto_cipher_mode_t *m);
	};

	/**
	 * @brief AEAD streaming state (GCM), owned by the caller
	 *
	 * CBC and CTR do not use this struct. buf holds a partial block,
	 * iv is the counter, auth is the GHASH accumulator, tag holds the
	 * tag or the hash subkey H.
	 */
	struct mp_crypto_cipher_mode_s {
		/** the chosen AEAD, NULL before init */
		const mp_crypto_cipher_mode_algo_t *algo;
		/** the caller's started cipher, used block by block */
		mp_crypto_cipher_t *cipher;
		/** bytes currently in buf */
		unsigned int leftover;
		/** a partial GCM block */
		uint8_t buf[MP_CRYPTO_MODE_BLOCK_MAX];
		/** GCM counter */
		uint8_t iv[MP_CRYPTO_MODE_BLOCK_MAX];
		/** GHASH accumulator */
		uint8_t auth[MP_CRYPTO_MODE_BLOCK_MAX];
		/** GCM tag, or the hash subkey H */
		uint8_t tag[MP_CRYPTO_MODE_BLOCK_MAX];
		/** GCM precomputed tag mask E(J0) */
		uint8_t j0[MP_CRYPTO_MODE_BLOCK_MAX];
		/** GCM keystream block */
		uint8_t ks[MP_CRYPTO_MODE_BLOCK_MAX];
		/** GCM keystream bytes left in ks */
		unsigned int ksLeft;
		/** AAD length in bytes (GCM). The length block stores this times 8. */
		uint64_t aadLen;
		/** ciphertext length in bytes (GCM). The length block stores this times 8. */
		uint64_t ctrLen;
		/** TRUE for encryption. GCM streaming accepts only TRUE. */
		mp_bool_t encrypt;
		/** GCM phase: 0 = AAD, 1 = data, 2 = done */
		unsigned int phase;
	};

	/** @} */

	#ifdef SUPPORT_COMMON_CRYPTO_MODE_CBC
		/**
		 * CBC state. Confidentiality only: no tag and no associated data.
		 * A partial block stays in buf and is wiped by mp_crypto_cbc_free();
		 * it is never emitted. Padding belongs to the caller.
		 */
		typedef struct mp_crypto_cbc_s {
			mp_crypto_cipher_t *cipher;
			unsigned int leftover;
			uint8_t buf[MP_CRYPTO_MODE_BLOCK_MAX];
			uint8_t iv[MP_CRYPTO_MODE_BLOCK_MAX];
			/** TRUE after encrypt_init, FALSE after decrypt_init */
			mp_bool_t encrypt;
		} mp_crypto_cbc_t;

		/** FALSE when the IV is not 16 bytes or the cipher is not started */
		mp_ret_t mp_crypto_cbc_encrypt_init(mp_crypto_cbc_t *m, mp_crypto_cipher_t *cipher, const void *iv, unsigned int ivlen);
		mp_ret_t mp_crypto_cbc_decrypt_init(mp_crypto_cbc_t *m, mp_crypto_cipher_t *cipher, const void *iv, unsigned int ivlen);
		/** whole blocks written; 0 when this context was started for decryption */
		unsigned int mp_crypto_cbc_encrypt(mp_crypto_cbc_t *m, const void *in, unsigned int inlen, uint8_t *out);
		/** whole blocks written; 0 when this context was started for encryption */
		unsigned int mp_crypto_cbc_decrypt(mp_crypto_cbc_t *m, const void *in, unsigned int inlen, uint8_t *out);
		void mp_crypto_cbc_free(mp_crypto_cbc_t *m);
	#endif

	#ifdef SUPPORT_COMMON_CRYPTO_MODE_CTR
		/**
		 * CTR state. Confidentiality only. Encrypt and decrypt are the same
		 * XOR of the data with the keystream. No tag and no associated data.
		 */
		typedef struct mp_crypto_ctr_s {
			mp_crypto_cipher_t *cipher;
			/** keystream bytes still in ks */
			unsigned int leftover;
			uint8_t iv[MP_CRYPTO_MODE_BLOCK_MAX];
			uint8_t ks[MP_CRYPTO_MODE_BLOCK_MAX];
		} mp_crypto_ctr_t;

		/** FALSE when the IV is not 16 bytes or the cipher is not started */
		mp_ret_t mp_crypto_ctr_init(mp_crypto_ctr_t *m, mp_crypto_cipher_t *cipher, const void *iv, unsigned int ivlen);
		unsigned int mp_crypto_ctr_encrypt(mp_crypto_ctr_t *m, const void *in, unsigned int inlen, uint8_t *out);
		unsigned int mp_crypto_ctr_decrypt(mp_crypto_ctr_t *m, const void *in, unsigned int inlen, uint8_t *out);
		void mp_crypto_ctr_free(mp_crypto_ctr_t *m);
	#endif

	/** how many AEAD modes the build carries (GCM; not CBC or CTR) */
	int mp_crypto_cipher_mode_count(void);
	const mp_crypto_cipher_mode_algo_t *mp_crypto_cipher_mode_at(int index);
	/** "GCM", "gcm"; NULL when the build does not carry that AEAD */
	const mp_crypto_cipher_mode_algo_t *mp_crypto_cipher_mode_find(const char *name);

	/** FALSE when name is not an AEAD in the build, the nonce is wrong or the
	 *  cipher is not started. GCM returns FALSE when encrypt is FALSE:
	 *  streaming decrypt would release plaintext before the tag is checked.
	 *  Use mp_crypto_gcm_open(). CBC and CTR are not found here. */
	mp_ret_t mp_crypto_cipher_mode_init(mp_crypto_cipher_mode_t *m, const char *name, mp_crypto_cipher_t *cipher, const void *iv, unsigned int ivlen, mp_bool_t encrypt);
	/** bytes written to out; processes whole blocks, buffers the tail */
	unsigned int mp_crypto_cipher_mode_update(mp_crypto_cipher_mode_t *m, const void *in, unsigned int inlen, uint8_t *out);
	/** bytes of associated data absorbed */
	unsigned int mp_crypto_cipher_mode_aad(mp_crypto_cipher_mode_t *m, const void *aad, unsigned int len);
	/** bytes written to out, and the tag */
	unsigned int mp_crypto_cipher_mode_final(mp_crypto_cipher_mode_t *m, uint8_t *out, uint8_t *tag);
	/** wipes the mode state; safe on a mode already freed */
	void mp_crypto_cipher_mode_free(mp_crypto_cipher_mode_t *m);

	#ifdef SUPPORT_COMMON_CRYPTO_MODE_GCM
		/**
		 * SP 800-38D plaintext limit: 2^39-256 bits = 2^36-32 bytes.
		 * That is also 2^32-2 blocks, the last inc32 value that does not wrap.
		 */
		#define MP_CRYPTO_GCM_MAX ((((uint64_t)1) << 36) - 32)
		/** Largest AAD, in bytes, whose bit length still fits the 64-bit GHASH field. */
		#define MP_CRYPTO_GCM_AAD_MAX (UINT64_MAX / 8)

		/**
		 * @brief Encrypt and authenticate (GCM)
		 *
		 * A (key, iv) pair must never be repeated. This function does not
		 * generate the nonce; the caller may fill it with mp_crypto_rng_bytes().
		 * ptlen above MP_CRYPTO_GCM_MAX, or aadlen above MP_CRYPTO_GCM_AAD_MAX,
		 * returns FALSE before either buffer is read.
		 */
		mp_ret_t mp_crypto_gcm_seal(mp_crypto_cipher_t *cipher,
			const void *iv, unsigned int ivlen,
			const void *aad, uint64_t aadlen,
			const void *pt, uint64_t ptlen,
			uint8_t *ct, uint8_t *tag);
		/**
		 * @brief Verify the tag over the ciphertext, then decrypt (GCM)
		 *
		 * The plaintext buffer is written only after the tag matches
		 * (mp_ct_memneq). A mismatch wipes pt and returns FALSE.
		 * A length over the limit returns FALSE before the buffers are read.
		 * The 12-byte iv must never be reused with the same key; this
		 * function does not draw one.
		 */
		mp_ret_t mp_crypto_gcm_open(mp_crypto_cipher_t *cipher,
			const void *iv, unsigned int ivlen,
			const void *aad, uint64_t aadlen,
			const void *ct, uint64_t ctlen,
			const void *tag,
			uint8_t *pt);
	#endif

#endif
#endif
