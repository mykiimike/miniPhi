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
#ifdef SUPPORT_COMMON_CRYPTO_SIGN

#ifndef _HAVE_MP_COMMON_SIGN_H
	#define _HAVE_MP_COMMON_SIGN_H

	#include <stdint.h>
	#ifdef SUPPORT_COMMON_CRYPTO_FUSE
		#include <crypto/fuse.h>
	#else
		#ifndef _HAVE_MP_FUSE_T
			#define _HAVE_MP_FUSE_T
			typedef struct mp_crypto_fuse_s mp_crypto_fuse_t;
		#endif
	#endif

	/**
	 * @defgroup mpCommonSign
	 * @{
	 */

	/** Buffer sizes for the algorithms in the build. */
	#ifdef SUPPORT_COMMON_CRYPTO_SIGN_RSA
		#define MP_CRYPTO_SIGN_PRIV_MAX MP_CRYPTO_RSA_PRIV
		#define MP_CRYPTO_SIGN_PUB_MAX MP_CRYPTO_RSA_PUB
		#define MP_CRYPTO_SIGN_SIG_MAX MP_CRYPTO_RSA_SIG
	#else
		#define MP_CRYPTO_SIGN_PRIV_MAX 64
		#define MP_CRYPTO_SIGN_PUB_MAX 64
		#define MP_CRYPTO_SIGN_SIG_MAX 64
	#endif
	/* ecdsa_p256.h is included before this header. A masked P-256 key is larger than 64. */
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P256) && (MP_CRYPTO_ECDSA_P256_PRIV > MP_CRYPTO_SIGN_PRIV_MAX)
		#undef MP_CRYPTO_SIGN_PRIV_MAX
		#define MP_CRYPTO_SIGN_PRIV_MAX MP_CRYPTO_ECDSA_P256_PRIV
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P384) && (MP_CRYPTO_ECDSA_P384_PRIV > MP_CRYPTO_SIGN_PRIV_MAX)
		#undef MP_CRYPTO_SIGN_PRIV_MAX
		#define MP_CRYPTO_SIGN_PRIV_MAX MP_CRYPTO_ECDSA_P384_PRIV
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P384) && (MP_CRYPTO_ECDSA_P384_PUB > MP_CRYPTO_SIGN_PUB_MAX)
		#undef MP_CRYPTO_SIGN_PUB_MAX
		#define MP_CRYPTO_SIGN_PUB_MAX MP_CRYPTO_ECDSA_P384_PUB
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P384) && (MP_CRYPTO_ECDSA_P384_SIG > MP_CRYPTO_SIGN_SIG_MAX)
		#undef MP_CRYPTO_SIGN_SIG_MAX
		#define MP_CRYPTO_SIGN_SIG_MAX MP_CRYPTO_ECDSA_P384_SIG
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P521) && (MP_CRYPTO_ECDSA_P521_PRIV > MP_CRYPTO_SIGN_PRIV_MAX)
		#undef MP_CRYPTO_SIGN_PRIV_MAX
		#define MP_CRYPTO_SIGN_PRIV_MAX MP_CRYPTO_ECDSA_P521_PRIV
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P521) && (MP_CRYPTO_ECDSA_P521_PUB > MP_CRYPTO_SIGN_PUB_MAX)
		#undef MP_CRYPTO_SIGN_PUB_MAX
		#define MP_CRYPTO_SIGN_PUB_MAX MP_CRYPTO_ECDSA_P521_PUB
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P521) && (MP_CRYPTO_ECDSA_P521_SIG > MP_CRYPTO_SIGN_SIG_MAX)
		#undef MP_CRYPTO_SIGN_SIG_MAX
		#define MP_CRYPTO_SIGN_SIG_MAX MP_CRYPTO_ECDSA_P521_SIG
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_SECP256K1) && (MP_CRYPTO_ECDSA_SECP256K1_PRIV > MP_CRYPTO_SIGN_PRIV_MAX)
		#undef MP_CRYPTO_SIGN_PRIV_MAX
		#define MP_CRYPTO_SIGN_PRIV_MAX MP_CRYPTO_ECDSA_SECP256K1_PRIV
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_SECP256K1) && (MP_CRYPTO_ECDSA_SECP256K1_PUB > MP_CRYPTO_SIGN_PUB_MAX)
		#undef MP_CRYPTO_SIGN_PUB_MAX
		#define MP_CRYPTO_SIGN_PUB_MAX MP_CRYPTO_ECDSA_SECP256K1_PUB
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_SECP256K1) && (MP_CRYPTO_ECDSA_SECP256K1_SIG > MP_CRYPTO_SIGN_SIG_MAX)
		#undef MP_CRYPTO_SIGN_SIG_MAX
		#define MP_CRYPTO_SIGN_SIG_MAX MP_CRYPTO_ECDSA_SECP256K1_SIG
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP256R1) && (MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PRIV > MP_CRYPTO_SIGN_PRIV_MAX)
		#undef MP_CRYPTO_SIGN_PRIV_MAX
		#define MP_CRYPTO_SIGN_PRIV_MAX MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PRIV
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP256R1) && (MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PUB > MP_CRYPTO_SIGN_PUB_MAX)
		#undef MP_CRYPTO_SIGN_PUB_MAX
		#define MP_CRYPTO_SIGN_PUB_MAX MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PUB
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP256R1) && (MP_CRYPTO_ECDSA_BRAINPOOLP256R1_SIG > MP_CRYPTO_SIGN_SIG_MAX)
		#undef MP_CRYPTO_SIGN_SIG_MAX
		#define MP_CRYPTO_SIGN_SIG_MAX MP_CRYPTO_ECDSA_BRAINPOOLP256R1_SIG
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP384R1) && (MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PRIV > MP_CRYPTO_SIGN_PRIV_MAX)
		#undef MP_CRYPTO_SIGN_PRIV_MAX
		#define MP_CRYPTO_SIGN_PRIV_MAX MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PRIV
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP384R1) && (MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PUB > MP_CRYPTO_SIGN_PUB_MAX)
		#undef MP_CRYPTO_SIGN_PUB_MAX
		#define MP_CRYPTO_SIGN_PUB_MAX MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PUB
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP384R1) && (MP_CRYPTO_ECDSA_BRAINPOOLP384R1_SIG > MP_CRYPTO_SIGN_SIG_MAX)
		#undef MP_CRYPTO_SIGN_SIG_MAX
		#define MP_CRYPTO_SIGN_SIG_MAX MP_CRYPTO_ECDSA_BRAINPOOLP384R1_SIG
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP512R1) && (MP_CRYPTO_ECDSA_BRAINPOOLP512R1_PRIV > MP_CRYPTO_SIGN_PRIV_MAX)
		#undef MP_CRYPTO_SIGN_PRIV_MAX
		#define MP_CRYPTO_SIGN_PRIV_MAX MP_CRYPTO_ECDSA_BRAINPOOLP512R1_PRIV
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP512R1) && (MP_CRYPTO_ECDSA_BRAINPOOLP512R1_PUB > MP_CRYPTO_SIGN_PUB_MAX)
		#undef MP_CRYPTO_SIGN_PUB_MAX
		#define MP_CRYPTO_SIGN_PUB_MAX MP_CRYPTO_ECDSA_BRAINPOOLP512R1_PUB
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP512R1) && (MP_CRYPTO_ECDSA_BRAINPOOLP512R1_SIG > MP_CRYPTO_SIGN_SIG_MAX)
		#undef MP_CRYPTO_SIGN_SIG_MAX
		#define MP_CRYPTO_SIGN_SIG_MAX MP_CRYPTO_ECDSA_BRAINPOOLP512R1_SIG
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_SM2) && (MP_CRYPTO_SM2_PRIV > MP_CRYPTO_SIGN_PRIV_MAX)
		#undef MP_CRYPTO_SIGN_PRIV_MAX
		#define MP_CRYPTO_SIGN_PRIV_MAX MP_CRYPTO_SM2_PRIV
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_SM2) && (MP_CRYPTO_SM2_PUB > MP_CRYPTO_SIGN_PUB_MAX)
		#undef MP_CRYPTO_SIGN_PUB_MAX
		#define MP_CRYPTO_SIGN_PUB_MAX MP_CRYPTO_SM2_PUB
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_SM2) && (MP_CRYPTO_SM2_SIG > MP_CRYPTO_SIGN_SIG_MAX)
		#undef MP_CRYPTO_SIGN_SIG_MAX
		#define MP_CRYPTO_SIGN_SIG_MAX MP_CRYPTO_SM2_SIG
	#endif
	/* ed25519.h is included before this header. A masked Ed25519 key is 160 bytes. */
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ED25519) && (MP_CRYPTO_ED25519_PRIV > MP_CRYPTO_SIGN_PRIV_MAX)
		#undef MP_CRYPTO_SIGN_PRIV_MAX
		#define MP_CRYPTO_SIGN_PRIV_MAX MP_CRYPTO_ED25519_PRIV
	#endif
	/* ed448.h is included before this header. A masked Ed448 key is 285 bytes. */
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_EDDSA_ED448) && (MP_CRYPTO_ED448_PRIV > MP_CRYPTO_SIGN_PRIV_MAX)
		#undef MP_CRYPTO_SIGN_PRIV_MAX
		#define MP_CRYPTO_SIGN_PRIV_MAX MP_CRYPTO_ED448_PRIV
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_EDDSA_ED448) && (MP_CRYPTO_ED448_PUB > MP_CRYPTO_SIGN_PUB_MAX)
		#undef MP_CRYPTO_SIGN_PUB_MAX
		#define MP_CRYPTO_SIGN_PUB_MAX MP_CRYPTO_ED448_PUB
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_EDDSA_ED448) && (MP_CRYPTO_ED448_SIG > MP_CRYPTO_SIGN_SIG_MAX)
		#undef MP_CRYPTO_SIGN_SIG_MAX
		#define MP_CRYPTO_SIGN_SIG_MAX MP_CRYPTO_ED448_SIG
	#endif
	/* mldsa.h is included before this header. A masked ML-DSA key is 18592 to 35488 bytes. */
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_MLDSA) && (MP_CRYPTO_MLDSA_PRIV > MP_CRYPTO_SIGN_PRIV_MAX)
		#undef MP_CRYPTO_SIGN_PRIV_MAX
		#define MP_CRYPTO_SIGN_PRIV_MAX MP_CRYPTO_MLDSA_PRIV
	#endif
	/* mayo.h is included before this header. */
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_MAYO) && (MP_CRYPTO_MAYO_PRIV > MP_CRYPTO_SIGN_PRIV_MAX)
		#undef MP_CRYPTO_SIGN_PRIV_MAX
		#define MP_CRYPTO_SIGN_PRIV_MAX MP_CRYPTO_MAYO_PRIV
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_MAYO) && (MP_CRYPTO_MAYO_PK_SIZE > MP_CRYPTO_SIGN_PUB_MAX)
		#undef MP_CRYPTO_SIGN_PUB_MAX
		#define MP_CRYPTO_SIGN_PUB_MAX MP_CRYPTO_MAYO_PK_SIZE
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_MAYO) && (MP_CRYPTO_MAYO_SIG_SIZE > MP_CRYPTO_SIGN_SIG_MAX)
		#undef MP_CRYPTO_SIGN_SIG_MAX
		#define MP_CRYPTO_SIGN_SIG_MAX MP_CRYPTO_MAYO_SIG_SIZE
	#endif
	/* uov.h is included before this header. */
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_UOV) && (MP_CRYPTO_UOV_PRIV > MP_CRYPTO_SIGN_PRIV_MAX)
		#undef MP_CRYPTO_SIGN_PRIV_MAX
		#define MP_CRYPTO_SIGN_PRIV_MAX MP_CRYPTO_UOV_PRIV
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_UOV) && (MP_CRYPTO_UOV_PK > MP_CRYPTO_SIGN_PUB_MAX)
		#undef MP_CRYPTO_SIGN_PUB_MAX
		#define MP_CRYPTO_SIGN_PUB_MAX MP_CRYPTO_UOV_PK
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_UOV) && (MP_CRYPTO_UOV_SIG > MP_CRYPTO_SIGN_SIG_MAX)
		#undef MP_CRYPTO_SIGN_SIG_MAX
		#define MP_CRYPTO_SIGN_SIG_MAX MP_CRYPTO_UOV_SIG
	#endif
	/* fndsa.h is included before this header. A masked FN-DSA-1024 key is 12289 bytes. */
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_FNDSA) && (MP_CRYPTO_FNDSA_PRIV > MP_CRYPTO_SIGN_PRIV_MAX)
		#undef MP_CRYPTO_SIGN_PRIV_MAX
		#define MP_CRYPTO_SIGN_PRIV_MAX MP_CRYPTO_FNDSA_PRIV
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_FNDSA) && (MP_CRYPTO_FNDSA_PK_SIZE > MP_CRYPTO_SIGN_PUB_MAX)
		#undef MP_CRYPTO_SIGN_PUB_MAX
		#define MP_CRYPTO_SIGN_PUB_MAX MP_CRYPTO_FNDSA_PK_SIZE
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_FNDSA) && (MP_CRYPTO_FNDSA_SIG_SIZE > MP_CRYPTO_SIGN_SIG_MAX)
		#undef MP_CRYPTO_SIGN_SIG_MAX
		#define MP_CRYPTO_SIGN_SIG_MAX MP_CRYPTO_FNDSA_SIG_SIZE
	#endif

	typedef struct mp_crypto_sign_algo_s mp_crypto_sign_algo_t;

	/** one algorithm of the build */
	struct mp_crypto_sign_algo_s {
		/** module name, "ED25519" */
		const char *name;
		/** display name, "Ed25519" */
		const char *label;
		/** private key bytes */
		unsigned int privSize;
		/** public key bytes */
		unsigned int pubSize;
		/** signature bytes */
		unsigned int sigSize;

		mp_ret_t (*keypair)(const void *seed, unsigned int seedlen, void *priv, void *pub);
		unsigned int (*sign)(const void *priv, const void *msg, unsigned int len, uint8_t *sig);
		mp_bool_t (*verify)(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen);
		/**
		 * Fuse path. NULL until this algorithm has a slot. wrapped is that
		 * algorithm's blob; RSA's is MP_CRYPTO_RSA_FUSE_WRAPPED bytes.
		 */
		unsigned int (*sign_fuse)(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig);
		/** Sign from priv into a refreshed priv_out, priv untouched. NULL: the dispatcher signs a copy. */
		unsigned int (*sign_to)(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig);
	};

	/** @} */

	int mp_crypto_sign_count(void);
	const mp_crypto_sign_algo_t *mp_crypto_sign_at(int index);
	/** "ED25519", "ed25519"...; NULL when the build does not carry it */
	const mp_crypto_sign_algo_t *mp_crypto_sign_find(const char *name);

	/** FALSE when name is unknown or the seed is too short */
	mp_ret_t mp_crypto_sign_keypair(const char *name, const void *seed, unsigned int seedlen, void *priv, void *pub);
	/**
	 * Signature bytes, or 0.
	 * LMS mutates priv: it is an mp_crypto_lms_priv_t. Sign reserves leaf q
	 * under the lock, then signs only after that key's persist callback (and
	 * load, when set) confirms the new state; a refused persist burns q.
	 * With MP_CRYPTO_SCA, ECDSA P-256, Ed25519 and ML-DSA write refreshed
	 * shares back through priv; a caller that persists priv persists a copy
	 * or uses mp_crypto_sign_to().
	 */
	unsigned int mp_crypto_sign(const char *name, const void *priv, const void *msg, unsigned int len, uint8_t *sig);
	/**
	 * Signature bytes, or 0. priv is never written; the refreshed key goes
	 * to priv_out (privSize bytes, no overlap with priv or sig). LMS is
	 * refused.
	 */
	unsigned int mp_crypto_sign_to(const char *name, const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig);
	/**
	 * Signature bytes from a fuse slot, or 0. wrapped is the algorithm's blob.
	 * An algorithm with no fuse path prints once and returns 0.
	 */
	unsigned int mp_crypto_sign_fuse(const char *name, const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig);
	/** NO when name is unknown or the signature does not check */
	mp_bool_t mp_crypto_sign_verify(const char *name, const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen);

#endif
#endif
