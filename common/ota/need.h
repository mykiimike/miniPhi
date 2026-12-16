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

/* Included before <mp.h>. Selects the crypto modules this suite calls.
 * The host tool defines MP_OTA_HOST. Firmware does not. */

#ifndef _HAVE_OTA_NEED_H
	#define _HAVE_OTA_NEED_H

	#include "format.h"

	#ifndef SUPPORT_COMMON_OTA
		#define SUPPORT_COMMON_OTA
	#endif

	/* The host stand-in of mp.h compiles ct.c and, with MP_CRYPTO_SCA, the
	 * mask sources into every translation unit. One unit provides them. */
	#if defined(MP_OTA_HOST) && !defined(MP_OTA_PROVIDE_CRYPTO)
		#define _MP_COMMON_CRYPTO_CT_C
		#define _MP_COMMON_CRYPTO_MASK_C
		#define _MP_COMMON_CRYPTO_MASK_SHA2_C
		#define _MP_COMMON_CRYPTO_MASK_KECCAK_C
	#endif

	/* A written firmware config may name an accelerator. The host has none. */
	#ifdef MP_OTA_HOST
		#undef MP_ARCH_AES
		#undef MP_ARCH_AES_SCA
		#undef MP_ARCH_SHA1
		#undef MP_ARCH_SHA256
		#undef MP_ARCH_SHA384
		#undef MP_ARCH_SHA512
		#undef MP_ARCH_HMAC
		#undef MP_ARCH_HMAC_SCA
		#undef MP_ARCH_ED25519
		#undef MP_ARCH_ECDSA_P256
		#undef MP_ARCH_LMS
		#undef MP_ARCH_MLDSA
		#undef MP_ARCH_SLH
	#endif

	#if MP_OTA_SIGN == MP_OTA_SIGN_ED25519 || MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P256 || MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P384 || MP_OTA_SIGN == MP_OTA_SIGN_LMS || MP_OTA_SIGN == MP_OTA_SIGN_MLDSA || MP_OTA_SIGN == MP_OTA_SIGN_SLHDSA || MP_OTA_SIGN_PQ == MP_OTA_SIGN_MLDSA || MP_OTA_SIGN_PQ == MP_OTA_SIGN_SLHDSA
		#define SUPPORT_COMMON_CRYPTO_LOCK
	#endif

	#if MP_OTA_SIGN == MP_OTA_SIGN_ED25519 || MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P256 || MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P384
		#define SUPPORT_COMMON_CRYPTO_BN
	#endif

	/* P-384's payload digest is SHA-384. SLH, even as the second signature,
	 * still hashes with SHA-256. */
	#if MP_OTA_SIGN != MP_OTA_SIGN_ECDSA_P384 || MP_OTA_SIGN_PQ == MP_OTA_SIGN_SLHDSA
		#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
	#endif

	#if MP_OTA_SIGN == MP_OTA_SIGN_ED25519 || MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P384
		#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
	#endif

	#if MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P384
		#define SUPPORT_COMMON_CRYPTO_HASH_SHA384
	#endif

	#if MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P256 || MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P384
		#define SUPPORT_COMMON_CRYPTO_HASH
		#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
	#endif

	#if MP_OTA_SIGN == MP_OTA_SIGN_MLDSA || MP_OTA_SIGN_PQ == MP_OTA_SIGN_MLDSA
		#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
	#endif

	#if MP_OTA_SIGN == MP_OTA_SIGN_ED25519
		#define SUPPORT_COMMON_CRYPTO_SIGN_ED25519
		#define SUPPORT_COMMON_CRYPTO_ECC_EDWARDS_ED25519
	#endif
	#if MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P256
		#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P256
		#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
	#endif
	#if MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P384
		#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P384
		#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
	#endif
	#if MP_OTA_SIGN == MP_OTA_SIGN_LMS
		#define SUPPORT_COMMON_CRYPTO_SIGN_LMS
	#endif
	#if MP_OTA_SIGN == MP_OTA_SIGN_MLDSA || MP_OTA_SIGN_PQ == MP_OTA_SIGN_MLDSA
		#define SUPPORT_COMMON_CRYPTO_SIGN_MLDSA
	#endif
	#if MP_OTA_SIGN == MP_OTA_SIGN_SLHDSA || MP_OTA_SIGN_PQ == MP_OTA_SIGN_SLHDSA
		#define SUPPORT_COMMON_CRYPTO_SIGN_SLH
	#endif

	#if MP_OTA_CIPHER == MP_OTA_CIPHER_CHACHA20_POLY1305
		#define SUPPORT_COMMON_CRYPTO_CIPHER_CHACHA20
		#define SUPPORT_COMMON_CRYPTO_MAC_POLY1305
		#define SUPPORT_COMMON_CRYPTO_MODE_CHACHA20_POLY1305
	#elif MP_OTA_CIPHER == MP_OTA_CIPHER_AES128_GCM || MP_OTA_CIPHER == MP_OTA_CIPHER_AES256_GCM
		#define SUPPORT_COMMON_CRYPTO_CIPHER
		#define SUPPORT_COMMON_CRYPTO_CIPHER_AES
		#define SUPPORT_COMMON_CRYPTO_MODE
		#define SUPPORT_COMMON_CRYPTO_MODE_GCM
		/* The host compiles AES in this tool. Its key size is the OTA cipher,
		 * not a firmware MP_CRYPTO_AES_BITS that may name the other length. */
		#ifdef MP_OTA_HOST
			#undef MP_CRYPTO_AES_BITS
		#endif
		#ifndef MP_CRYPTO_AES_BITS
			#if MP_OTA_CIPHER == MP_OTA_CIPHER_AES128_GCM
				#define MP_CRYPTO_AES_BITS 128
			#else
				#define MP_CRYPTO_AES_BITS 256
			#endif
		#endif
	#endif

	/* -Ibuild/include is first, so <mp.h> there is the firmware header.
	 * The host tool uses the stand-in, included by path, which sets _MP_H
	 * and makes the later <mp.h> a no-op. A written config may also turn on
	 * device and power; those headers are not part of this tool. */
	#ifdef MP_OTA_HOST
		#undef SUPPORT_COMMON_DEVICE
		#undef SUPPORT_COMMON_COMMANDER
		#undef SUPPORT_COMMON_POWER
		#include "../test/mp.h"
	#endif

#endif
