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

#ifndef _HAVE_OTA_SUITE_H
	#define _HAVE_OTA_SUITE_H

	#include "format.h"

	#if MP_OTA_SIGN == MP_OTA_SIGN_ED25519
		#include <crypto/ed25519.h>
		#define MP_OTA_SIGN_PRIV MP_CRYPTO_ED25519_PRIV
		#define MP_OTA_SIGN_PUB MP_CRYPTO_ED25519_PUB
		#define MP_OTA_SIGN_SIG MP_CRYPTO_ED25519_SIG
		#define MP_OTA_SIGN_SEED 32
		#define MP_OTA_SIGN_STORE MP_OTA_SIGN_PRIV
	#elif MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P256
		#include <crypto/ecdsa_p256.h>
		#define MP_OTA_SIGN_PRIV MP_CRYPTO_ECDSA_P256_PRIV
		#define MP_OTA_SIGN_PUB MP_CRYPTO_ECDSA_P256_PUB
		#define MP_OTA_SIGN_SIG MP_CRYPTO_ECDSA_P256_SIG
		#define MP_OTA_SIGN_SEED 64
		#define MP_OTA_SIGN_STORE MP_OTA_SIGN_PRIV
	#elif MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P384
		#include <crypto/ecdsa_p384.h>
		#define MP_OTA_SIGN_PRIV MP_CRYPTO_ECDSA_P384_PRIV
		#define MP_OTA_SIGN_PUB MP_CRYPTO_ECDSA_P384_PUB
		#define MP_OTA_SIGN_SIG MP_CRYPTO_ECDSA_P384_SIG
		#define MP_OTA_SIGN_SEED 96
		#define MP_OTA_SIGN_STORE MP_OTA_SIGN_PRIV
	#elif MP_OTA_SIGN == MP_OTA_SIGN_LMS
		#include <crypto/lms.h>
		#define MP_OTA_SIGN_PRIV sizeof(mp_crypto_lms_priv_t)
		#define MP_OTA_SIGN_PUB MP_CRYPTO_LMS_PUB
		#define MP_OTA_SIGN_SIG MP_CRYPTO_LMS_SIG
		#define MP_OTA_SIGN_SEED 48
		/* I || seed || q. The struct's callbacks are not stored. */
		#define MP_OTA_SIGN_STORE MP_CRYPTO_LMS_PRIV
	#elif MP_OTA_SIGN == MP_OTA_SIGN_MLDSA
		#include <crypto/mldsa.h>
		#define MP_OTA_SIGN_PRIV MP_CRYPTO_MLDSA_PRIV
		#define MP_OTA_SIGN_PUB MP_CRYPTO_MLDSA_PK_SIZE
		#define MP_OTA_SIGN_SIG MP_CRYPTO_MLDSA_SIG_SIZE
		#define MP_OTA_SIGN_SEED 32
		#define MP_OTA_SIGN_STORE MP_OTA_SIGN_PRIV
	#elif MP_OTA_SIGN == MP_OTA_SIGN_SLHDSA
		#include <crypto/slh.h>
		#define MP_OTA_SIGN_PRIV MP_CRYPTO_SLH_SK_SIZE
		#define MP_OTA_SIGN_PUB MP_CRYPTO_SLH_PK_SIZE
		#define MP_OTA_SIGN_SIG MP_CRYPTO_SLH_SIG_SIZE
		#define MP_OTA_SIGN_SEED 48
		#define MP_OTA_SIGN_STORE MP_OTA_SIGN_PRIV
	#else
		#error "MP_OTA_SIGN is not a known suite"
	#endif

	#if MP_OTA_SIGN_PQ == MP_OTA_SIGN_NONE
		#define MP_OTA_PQ_PRIV 0
		#define MP_OTA_PQ_PUB 0
		#define MP_OTA_PQ_SIG 0
		#define MP_OTA_PQ_SEED 0
	#elif MP_OTA_SIGN_PQ == MP_OTA_SIGN_MLDSA
		#include <crypto/mldsa.h>
		#define MP_OTA_PQ_PRIV MP_CRYPTO_MLDSA_PRIV
		#define MP_OTA_PQ_PUB MP_CRYPTO_MLDSA_PK_SIZE
		#define MP_OTA_PQ_SIG MP_CRYPTO_MLDSA_SIG_SIZE
		#define MP_OTA_PQ_SEED 32
	#elif MP_OTA_SIGN_PQ == MP_OTA_SIGN_SLHDSA
		#include <crypto/slh.h>
		#define MP_OTA_PQ_PRIV MP_CRYPTO_SLH_SK_SIZE
		#define MP_OTA_PQ_PUB MP_CRYPTO_SLH_PK_SIZE
		#define MP_OTA_PQ_SIG MP_CRYPTO_SLH_SIG_SIZE
		#define MP_OTA_PQ_SEED 48
	#else
		#error "MP_OTA_SIGN_PQ is not a known suite"
	#endif

	#define MP_OTA_SIG_SIZE (MP_OTA_SIGN_SIG + MP_OTA_PQ_SIG)

	#if MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P384
		#define MP_OTA_DIGEST_USED 48
	#else
		#define MP_OTA_DIGEST_USED 32
	#endif

	#if MP_OTA_CIPHER == MP_OTA_CIPHER_CHACHA20_POLY1305 || MP_OTA_CIPHER == MP_OTA_CIPHER_AES256_GCM
		#define MP_OTA_CIPHER_KEY 32
	#elif MP_OTA_CIPHER == MP_OTA_CIPHER_AES128_GCM
		#define MP_OTA_CIPHER_KEY 16
	#else
		#error "MP_OTA_CIPHER is not a known suite"
	#endif

	/** Cipher key stored with the trust material. AES-128 uses the first 16. */
	#define MP_OTA_CIPHER_STORE 32

	/** @param id MP_OTA_SIGN_* value. @return A short name, or "unknown". */
	const char *mp_ota_sign_label(unsigned int id);
	/** @param id MP_OTA_CIPHER_* value. @return A short name, or "unknown". */
	const char *mp_ota_cipher_label(unsigned int id);

	/** @return Name of the compiled classical signature. */
	const char *mp_ota_sign_name(void);
	/** @return Name of the compiled second signature, "none" when there is none. */
	const char *mp_ota_sign_pq_name(void);
	/** @return Name of the compiled cipher. */
	const char *mp_ota_cipher_name(void);
	/** @return Name of the payload digest. */
	const char *mp_ota_digest_name(void);

	/**
	 * MCU name stamped into an envelope.
	 * PHI_BUILD_MCU when that macro exists, otherwise "host".
	 */
	const char *mp_ota_mcu_name(void);
	/**
	 * Board name stamped into an envelope.
	 * PHI_BUILD_BOARD when that macro exists, otherwise "none".
	 */
	const char *mp_ota_board_name(void);

#endif
