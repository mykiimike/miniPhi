/* miniPhi - RTOS, GPL-3.0-or-later */
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_UOV

#ifndef _HAVE_MP_COMMON_UOV_H
	#define _HAVE_MP_COMMON_UOV_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonUov UOV
	 * @{
	 *
	 * Unbalanced Oil and Vinegar, specification version 2.0 (5 February 2025).
	 * One parameter set per build: uov-Ip, uov-Is, uov-III or uov-V.
	 * The stored keys are the document's compressed pair (pkc+skc): a 32-byte
	 * seed and seed_pk || P3. Signing and verification stream P1 and P2 from
	 * AES-128-CTR. With MP_CRYPTO_SCA the seed is two Boolean shares.
	 */

	/* MP_CRYPTO_UOV_SET is the configurator token Ip, Is, III or V. */
	#ifndef MP_CRYPTO_UOV_SET
		#define MP_CRYPTO_UOV_SET Ip
	#endif
	#define _UOV_WHICH_(set) _UOV_WHICH_##set
	#define _UOV_WHICH(set) _UOV_WHICH_(set)
	#define _UOV_WHICH_Ip 1
	#define _UOV_WHICH_Is 2
	#define _UOV_WHICH_III 3
	#define _UOV_WHICH_V 4

	#if _UOV_WHICH(MP_CRYPTO_UOV_SET) == 1
		#define MP_CRYPTO_UOV_Q 256
		#define MP_CRYPTO_UOV_N 112
		#define MP_CRYPTO_UOV_M 44
		#define MP_CRYPTO_UOV_V 68
		#define MP_CRYPTO_UOV_PK 43576u
		#define MP_CRYPTO_UOV_SIG 128u
	#elif _UOV_WHICH(MP_CRYPTO_UOV_SET) == 2
		#define MP_CRYPTO_UOV_Q 16
		#define MP_CRYPTO_UOV_N 160
		#define MP_CRYPTO_UOV_M 64
		#define MP_CRYPTO_UOV_V 96
		#define MP_CRYPTO_UOV_PK 66576u
		#define MP_CRYPTO_UOV_SIG 96u
	#elif _UOV_WHICH(MP_CRYPTO_UOV_SET) == 3
		#define MP_CRYPTO_UOV_Q 256
		#define MP_CRYPTO_UOV_N 184
		#define MP_CRYPTO_UOV_M 72
		#define MP_CRYPTO_UOV_V 112
		#define MP_CRYPTO_UOV_PK 189232u
		#define MP_CRYPTO_UOV_SIG 200u
	#elif _UOV_WHICH(MP_CRYPTO_UOV_SET) == 4
		#define MP_CRYPTO_UOV_Q 256
		#define MP_CRYPTO_UOV_N 244
		#define MP_CRYPTO_UOV_M 96
		#define MP_CRYPTO_UOV_V 148
		#define MP_CRYPTO_UOV_PK 446992u
		#define MP_CRYPTO_UOV_SIG 260u
	#else
		#error "MP_CRYPTO_UOV_SET must be Ip, Is, III or V"
	#endif

	/** Compact secret seed, specification |csk|. */
	#define MP_CRYPTO_UOV_SK 32u

	#ifdef MP_CRYPTO_SCA
		#define MP_CRYPTO_UOV_PRIV (MP_CRYPTO_UOV_SK * 2u)
	#else
		#define MP_CRYPTO_UOV_PRIV MP_CRYPTO_UOV_SK
	#endif

	#ifndef MP_CRYPTO_UOV_SLOTS
		#define MP_CRYPTO_UOV_SLOTS 1
	#endif

	/**
	 * Key pair from seedlen bytes. Needs MP_CRYPTO_UOV_SK bytes: that is
	 * seed_sk. Writes priv (MP_CRYPTO_UOV_PRIV) and pub (MP_CRYPTO_UOV_PK).
	 * FALSE, and neither buffer written, when the seed is short or, with
	 * MP_CRYPTO_SCA, the mask generator has no entropy.
	 */
	mp_ret_t mp_crypto_uov_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub);

	/**
	 * Signature of len message bytes, or 0 and sig left untouched.
	 * MP_CRYPTO_UOV_DETERMINISTIC sets the salt to SHAKE-256(seed_sk ||
	 * message), 16 bytes, which is the known-answer salt. Otherwise the
	 * salt is MP_CRYPTO_UOV_SK-independent output of mp_crypto_rng_bytes;
	 * a failed draw writes nothing. With MP_CRYPTO_SCA a failed mask
	 * generator writes nothing and does not evaluate the map. A successful
	 * call refreshes the stored shares back through priv.
	 */
	unsigned int mp_crypto_uov_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig);

	/**
	 * Same signature as mp_crypto_uov_sign. priv is not written. The
	 * refreshed key is priv_out (MP_CRYPTO_UOV_PRIV bytes, no overlap
	 * with priv or sig).
	 */
	unsigned int mp_crypto_uov_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig);

	/** YES when siglen is MP_CRYPTO_UOV_SIG and the signature checks. */
	mp_bool_t mp_crypto_uov_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen);

	/** @} */
#endif
#endif
