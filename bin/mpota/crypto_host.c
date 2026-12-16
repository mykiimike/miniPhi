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

/* Host crypto for mpota. This is the only file that includes crypto sources.
 * The default build is Ed25519 and ChaCha20-Poly1305. The other suites are
 * real includes, compiled only when MP_OTA_SIGN, MP_OTA_SIGN_PQ or
 * MP_OTA_CIPHER select them. No kernel RNG is linked: ECDSA stays on
 * RFC 6979, ML-DSA signs with rnd 0, and SLH is deterministic here. */

#include <stdio.h>
#include <stdarg.h>

#ifndef MP_OTA_HOST
	#define MP_OTA_HOST 1
#endif
#define MP_OTA_PROVIDE_CRYPTO 1
#include "../../common/ota/need.h"
#include <mp.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#ifdef SUPPORT_COMMON_CRYPTO_HASH_SHA512
	#include <crypto/sha512.h>
#endif
#ifdef SUPPORT_COMMON_CRYPTO_HASH_SHA384
	#include <crypto/sha384.h>
#endif
#ifdef SUPPORT_COMMON_CRYPTO_HASH_SHA256
	#include <crypto/sha256.h>
#endif
#ifdef SUPPORT_COMMON_CRYPTO_HASH_SHAKE
	#include <crypto/shake.h>
#endif
#ifdef SUPPORT_COMMON_CRYPTO_HASH
	#include <crypto/hash.h>
#endif
#ifdef SUPPORT_COMMON_CRYPTO_MAC_HMAC
	#include <crypto/hmac.h>
#endif
#ifdef SUPPORT_COMMON_CRYPTO_LOCK
	#include <crypto/lock.h>
#endif
#ifdef SUPPORT_COMMON_CRYPTO_BN
	#include <crypto/bn.h>
#endif
#ifdef SUPPORT_COMMON_CRYPTO_ECC_EDWARDS_ED25519
	#include <crypto/edwards25519.h>
	#include <crypto/ed25519.h>
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P256
	#include <crypto/ecdsa_p256.h>
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P384
	#include <crypto/ecdsa_p384.h>
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_LMS
	#include <crypto/lms.h>
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_MLDSA
	#include <crypto/mldsa.h>
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_SLH
	#include <crypto/slh.h>
#endif
#ifdef SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
	#include <crypto/weierstrass.h>
#endif
#ifdef SUPPORT_COMMON_CRYPTO_CIPHER_AES
	#include <crypto/aes.h>
	#include <crypto/cipher.h>
	#include <crypto/mode.h>
#endif

#ifdef SUPPORT_COMMON_CRYPTO_HASH_SHA512
	#define _sha512_k _phi_sha512_k
	#define _sha512_iv _phi_sha512_iv
	#include "../../common/crypto/hash/sha512/sha512.c"
	#undef _sha512_k
	#undef _sha512_iv
	#undef ROR
#endif
#ifdef SUPPORT_COMMON_CRYPTO_HASH_SHA384
	#include "../../common/crypto/hash/sha384/sha384.c"
#endif
#ifdef SUPPORT_COMMON_CRYPTO_HASH_SHA256
	#define _sha256_k _phi_sha256_k
	#define _sha256_iv _phi_sha256_iv
	#define _sha256_block _phi_sha256_block
	#include "../../common/crypto/hash/sha256/sha256.c"
	#undef _sha256_k
	#undef _sha256_iv
	#undef _sha256_block
	#undef ROR
#endif
#ifdef SUPPORT_COMMON_CRYPTO_HASH_SHAKE
	#include "../../common/crypto/hash/shake/shake.c"
#endif
#ifdef SUPPORT_COMMON_CRYPTO_HASH
	#include "../../common/crypto/hash/index.c"
#endif
#ifdef SUPPORT_COMMON_CRYPTO_MAC_HMAC
	#include "../../common/crypto/mac/hmac/hmac.c"
#endif
#ifdef SUPPORT_COMMON_CRYPTO_LOCK
	#include "../../common/crypto/lock/lock.c"
#endif
#ifdef SUPPORT_COMMON_CRYPTO_BN
	#define _wide _bn_wide
	#include "../../common/crypto/bn/bn.c"
	#undef _wide
#endif
#ifdef SUPPORT_COMMON_CRYPTO_ECC_EDWARDS_ED25519
	#include "../../common/crypto/ecc/edwards/ed25519/ed25519.c"
#endif
#ifdef SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
	#include "../../common/crypto/ecc/weierstrass/weierstrass.c"
#endif

#if MP_OTA_SIGN == MP_OTA_SIGN_ED25519
	#ifndef MP_CRYPTO_ED25519_VERIFY_SIGNED
		#define MP_CRYPTO_ED25519_VERIFY_SIGNED
	#endif
	#include "../../common/crypto/sign/eddsa/ed25519/ed25519.c"
#elif MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P256
	#ifndef MP_CRYPTO_ECDSA_VERIFY_SIGNED
		#define MP_CRYPTO_ECDSA_VERIFY_SIGNED
	#endif
	#include "../../common/crypto/sign/ecdsa/p256/ecdsa_p256.c"
	#undef W
#elif MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P384
	#ifndef MP_CRYPTO_ECDSA_P384_VERIFY_SIGNED
		#define MP_CRYPTO_ECDSA_P384_VERIFY_SIGNED
	#endif
	#include "../../common/crypto/sign/ecdsa/p384/ecdsa_p384.c"
	/* L and B stay defined for the whole translation unit otherwise, and B
	 * renames a parameter in gcm.c. */
	#undef L
	#undef B
#elif MP_OTA_SIGN == MP_OTA_SIGN_LMS
	#include "../../common/crypto/sign/lms/lms.c"
#elif MP_OTA_SIGN == MP_OTA_SIGN_MLDSA
	#include "../../common/crypto/sign/mldsa/mldsa.c"
#elif MP_OTA_SIGN == MP_OTA_SIGN_SLHDSA
	#ifndef MP_CRYPTO_SLH_DETERMINISTIC
		#define MP_CRYPTO_SLH_DETERMINISTIC
	#endif
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wunused-function"
	#include "../../common/crypto/sign/slh/slh.c"
	#pragma GCC diagnostic pop
#endif

#if MP_OTA_SIGN_PQ == MP_OTA_SIGN_MLDSA && MP_OTA_SIGN != MP_OTA_SIGN_MLDSA
	#include "../../common/crypto/sign/mldsa/mldsa.c"
#elif MP_OTA_SIGN_PQ == MP_OTA_SIGN_SLHDSA && MP_OTA_SIGN != MP_OTA_SIGN_SLHDSA
	#ifndef MP_CRYPTO_SLH_DETERMINISTIC
		#define MP_CRYPTO_SLH_DETERMINISTIC
	#endif
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wunused-function"
	#include "../../common/crypto/sign/slh/slh.c"
	#pragma GCC diagnostic pop
#endif

#if MP_OTA_CIPHER == MP_OTA_CIPHER_CHACHA20_POLY1305
	#define _le32 _cc_le32
	#define _le32_put _cc_le32_put
	#include "../../common/crypto/cipher/chacha20/chacha20.c"
	#undef _le32
	#undef _le32_put
	#include "../../common/crypto/mac/poly1305/poly1305.c"
	#include "../../common/crypto/mode/chacha20_poly1305/chacha20_poly1305.c"
#elif MP_OTA_CIPHER == MP_OTA_CIPHER_AES128_GCM || MP_OTA_CIPHER == MP_OTA_CIPHER_AES256_GCM
	#include "../../common/crypto/cipher/aes/aes.c"
	#include "../../common/crypto/cipher/index.c"
	#include "../../common/crypto/mode/gcm/gcm.c"
#endif
