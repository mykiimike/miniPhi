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

#ifdef SUPPORT_COMMON_CRYPTO_HASH_ASCON

#ifndef _HAVE_MP_COMMON_CRYPTO_ASCON_HASH_H
	#define _HAVE_MP_COMMON_CRYPTO_ASCON_HASH_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonAsconHash Ascon hash and XOF
	 * @ingroup mpCommon
	 * @brief Ascon-Hash256, Ascon-XOF128 and Ascon-CXOF128 (NIST SP 800-232)
	 *
	 * Parameter set, little-endian, rate 8 bytes, Ascon-p[12] only:
	 * Hash256 IV 0x0000080100cc0002, 32-byte digest.
	 * XOF128 IV 0x0000080000cc0003, output length chosen by the caller.
	 * CXOF128 IV 0x0000080000cc0004, customization string of at most 256 bytes.
	 * These are not the CAESAR or NIST-submission IVs.
	 *
	 * The streaming calls take public data. A secret message uses the
	 * *_secret calls, which exist when MP_CRYPTO_SCA is set. Those calls
	 * publish the digest and nothing else. They fail closed when the mask
	 * generator has no entropy.
	 *
	 * SP 800-232 does not approve HMAC over these functions.
	 * @{
	 */

	/** Ascon-Hash256 initial value, SP 800-232 Table 14 */
	#define MP_CRYPTO_ASCON_HASH256_IV UINT64_C(0x0000080100cc0002)
	/** Ascon-XOF128 initial value */
	#define MP_CRYPTO_ASCON_XOF128_IV UINT64_C(0x0000080000cc0003)
	/** Ascon-CXOF128 initial value */
	#define MP_CRYPTO_ASCON_CXOF128_IV UINT64_C(0x0000080000cc0004)
	/** Ascon-Hash256 digest, bytes */
	#define MP_CRYPTO_ASCON_HASH256_LEN 32u
	/** sponge rate, bytes */
	#define MP_CRYPTO_ASCON_HASH_RATE 8u
	/** Ascon-p rounds for every hash and XOF step */
	#define MP_CRYPTO_ASCON_HASH_ROUNDS 12u
	/** customization string limit, bytes (2048 bits) */
	#define MP_CRYPTO_ASCON_CXOF128_Z_MAX 256u

	typedef struct mp_crypto_ascon_hash_s mp_crypto_ascon_hash_t;

	struct mp_crypto_ascon_hash_s {
		uint64_t s[5];
		uint8_t buf[MP_CRYPTO_ASCON_HASH_RATE];
		uint8_t used;
		/** 0 absorbing, 1 squeezing, 2 dead */
		uint8_t phase;
		/** 1 Hash256, 2 XOF128, 3 CXOF128 */
		uint8_t kind;
	};

	/** Wipe the context and mark it dead. NULL is ignored. */
	void mp_crypto_ascon_hash_clear(mp_crypto_ascon_hash_t *ctx);

	/** Start Ascon-Hash256. NULL is ignored. */
	void mp_crypto_ascon_hash256_init(mp_crypto_ascon_hash_t *ctx);
	/**
	 * @brief Absorb a public message
	 * @return FALSE when the context is missing, dead, already squeezing,
	 * not Hash256, or data is NULL with a non-zero length. The context
	 * is unchanged in those cases.
	 */
	mp_ret_t mp_crypto_ascon_hash256_update(mp_crypto_ascon_hash_t *ctx, const void *data, uint64_t len);
	/**
	 * @brief 32-byte digest, then the context is dead
	 * @return FALSE, context and out unchanged, when out is NULL or the
	 * context cannot finish. A second call returns FALSE.
	 */
	mp_ret_t mp_crypto_ascon_hash256_final(mp_crypto_ascon_hash_t *ctx, uint8_t out[MP_CRYPTO_ASCON_HASH256_LEN]);
	/**
	 * @brief One-shot Ascon-Hash256
	 * @return FALSE, out unchanged, when out is NULL or data is NULL with a non-zero length
	 */
	mp_ret_t mp_crypto_ascon_hash256(const void *data, uint64_t len, uint8_t out[MP_CRYPTO_ASCON_HASH256_LEN]);

	/** Start Ascon-XOF128. NULL is ignored. */
	void mp_crypto_ascon_xof128_init(mp_crypto_ascon_hash_t *ctx);
	/** Absorb a public message. Same refusal as Hash256 update. */
	mp_ret_t mp_crypto_ascon_xof128_absorb(mp_crypto_ascon_hash_t *ctx, const void *data, uint64_t len);
	/**
	 * @brief Squeeze public output
	 *
	 * The first call with a non-zero length pads the message. A zero
	 * length returns TRUE and does not pad, so absorption can continue.
	 * After a non-zero squeeze, absorb returns FALSE.
	 */
	mp_ret_t mp_crypto_ascon_xof128_squeeze(mp_crypto_ascon_hash_t *ctx, uint8_t *out, uint64_t len);
	/** One-shot Ascon-XOF128. len 0, or a NULL out, returns FALSE and writes nothing. */
	mp_ret_t mp_crypto_ascon_xof128(const void *data, uint64_t datalen, uint8_t *out, uint64_t len);

	/**
	 * @brief Start Ascon-CXOF128
	 * @param[in] z Customization, or NULL when zlen is 0
	 * @param[in] zlen At most MP_CRYPTO_ASCON_CXOF128_Z_MAX
	 * @return FALSE, context dead, when zlen is too long or z is missing.
	 * The customization string is padded before this returns.
	 */
	mp_ret_t mp_crypto_ascon_cxof128_init(mp_crypto_ascon_hash_t *ctx, const void *z, unsigned int zlen);
	/** Absorb the public message. The customization string is already in the state. */
	mp_ret_t mp_crypto_ascon_cxof128_absorb(mp_crypto_ascon_hash_t *ctx, const void *data, uint64_t len);
	/** Squeeze. Same zero-length rule as XOF128. */
	mp_ret_t mp_crypto_ascon_cxof128_squeeze(mp_crypto_ascon_hash_t *ctx, uint8_t *out, uint64_t len);
	/** One-shot Ascon-CXOF128. A long customization string leaves out unchanged. */
	mp_ret_t mp_crypto_ascon_cxof128(const void *z, unsigned int zlen, const void *data, uint64_t datalen, uint8_t *out, uint64_t len);

	#ifdef MP_CRYPTO_SCA
		/**
		 * @brief Ascon-Hash256 of a secret message
		 *
		 * The sponge stays in Boolean shares. Only out is opened.
		 * FALSE, out unchanged, when the mask generator has no entropy.
		 */
		mp_ret_t mp_crypto_ascon_hash256_secret(const void *data, uint64_t len, uint8_t out[MP_CRYPTO_ASCON_HASH256_LEN]);
		/** Ascon-XOF128 of a secret message. len 0 returns FALSE. */
		mp_ret_t mp_crypto_ascon_xof128_secret(const void *data, uint64_t datalen, uint8_t *out, uint64_t len);
		/**
		 * Ascon-CXOF128. zlen is public. The bytes of z and of the message
		 * are absorbed as shares. zlen above the maximum returns FALSE.
		 */
		mp_ret_t mp_crypto_ascon_cxof128_secret(const void *z, unsigned int zlen, const void *data, uint64_t datalen, uint8_t *out, uint64_t len);
	#endif

	/** @} */

#endif
#endif
