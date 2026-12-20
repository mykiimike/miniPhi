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
#ifdef SUPPORT_COMMON_CRYPTO_KEM

#ifndef _HAVE_MP_COMMON_KEM_H
	#define _HAVE_MP_COMMON_KEM_H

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
	 * @defgroup mpCommonKem KEM API
	 * @{
	 */

	/** the largest key, ciphertext and secret this build can hold */
	#define MP_CRYPTO_KEM_PRIV_MAX 32
	#define MP_CRYPTO_KEM_PUB_MAX 32
	#define MP_CRYPTO_KEM_CT_MAX 32
	#define MP_CRYPTO_KEM_SS_MAX 32
	#define MP_CRYPTO_KEM_SEED_MAX 32
	#define MP_CRYPTO_KEM_COINS_MAX 32

	#if defined(SUPPORT_COMMON_CRYPTO_KEM_X25519) && (MP_CRYPTO_X25519_PRIV > MP_CRYPTO_KEM_PRIV_MAX)
		#undef MP_CRYPTO_KEM_PRIV_MAX
		#define MP_CRYPTO_KEM_PRIV_MAX MP_CRYPTO_X25519_PRIV
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_X25519) && (MP_CRYPTO_X25519_PUB > MP_CRYPTO_KEM_PUB_MAX)
		#undef MP_CRYPTO_KEM_PUB_MAX
		#define MP_CRYPTO_KEM_PUB_MAX MP_CRYPTO_X25519_PUB
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_X25519) && (MP_CRYPTO_X25519_CT > MP_CRYPTO_KEM_CT_MAX)
		#undef MP_CRYPTO_KEM_CT_MAX
		#define MP_CRYPTO_KEM_CT_MAX MP_CRYPTO_X25519_CT
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_X25519) && (MP_CRYPTO_X25519_SS > MP_CRYPTO_KEM_SS_MAX)
		#undef MP_CRYPTO_KEM_SS_MAX
		#define MP_CRYPTO_KEM_SS_MAX MP_CRYPTO_X25519_SS
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_X25519) && (MP_CRYPTO_X25519_SEED > MP_CRYPTO_KEM_SEED_MAX)
		#undef MP_CRYPTO_KEM_SEED_MAX
		#define MP_CRYPTO_KEM_SEED_MAX MP_CRYPTO_X25519_SEED
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_X25519) && (MP_CRYPTO_X25519_COINS > MP_CRYPTO_KEM_COINS_MAX)
		#undef MP_CRYPTO_KEM_COINS_MAX
		#define MP_CRYPTO_KEM_COINS_MAX MP_CRYPTO_X25519_COINS
	#endif

	#if defined(SUPPORT_COMMON_CRYPTO_KEM_X448) && (MP_CRYPTO_X448_PRIV > MP_CRYPTO_KEM_PRIV_MAX)
		#undef MP_CRYPTO_KEM_PRIV_MAX
		#define MP_CRYPTO_KEM_PRIV_MAX MP_CRYPTO_X448_PRIV
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_X448) && (MP_CRYPTO_X448_PUB > MP_CRYPTO_KEM_PUB_MAX)
		#undef MP_CRYPTO_KEM_PUB_MAX
		#define MP_CRYPTO_KEM_PUB_MAX MP_CRYPTO_X448_PUB
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_X448) && (MP_CRYPTO_X448_CT > MP_CRYPTO_KEM_CT_MAX)
		#undef MP_CRYPTO_KEM_CT_MAX
		#define MP_CRYPTO_KEM_CT_MAX MP_CRYPTO_X448_CT
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_X448) && (MP_CRYPTO_X448_SS > MP_CRYPTO_KEM_SS_MAX)
		#undef MP_CRYPTO_KEM_SS_MAX
		#define MP_CRYPTO_KEM_SS_MAX MP_CRYPTO_X448_SS
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_X448) && (MP_CRYPTO_X448_SEED > MP_CRYPTO_KEM_SEED_MAX)
		#undef MP_CRYPTO_KEM_SEED_MAX
		#define MP_CRYPTO_KEM_SEED_MAX MP_CRYPTO_X448_SEED
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_X448) && (MP_CRYPTO_X448_COINS > MP_CRYPTO_KEM_COINS_MAX)
		#undef MP_CRYPTO_KEM_COINS_MAX
		#define MP_CRYPTO_KEM_COINS_MAX MP_CRYPTO_X448_COINS
	#endif

	#if defined(SUPPORT_COMMON_CRYPTO_KEM_MLKEM) && (MP_CRYPTO_MLKEM_PRIV > MP_CRYPTO_KEM_PRIV_MAX)
		#undef MP_CRYPTO_KEM_PRIV_MAX
		#define MP_CRYPTO_KEM_PRIV_MAX MP_CRYPTO_MLKEM_PRIV
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_MLKEM) && (MP_CRYPTO_MLKEM_PUB > MP_CRYPTO_KEM_PUB_MAX)
		#undef MP_CRYPTO_KEM_PUB_MAX
		#define MP_CRYPTO_KEM_PUB_MAX MP_CRYPTO_MLKEM_PUB
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_MLKEM) && (MP_CRYPTO_MLKEM_CT > MP_CRYPTO_KEM_CT_MAX)
		#undef MP_CRYPTO_KEM_CT_MAX
		#define MP_CRYPTO_KEM_CT_MAX MP_CRYPTO_MLKEM_CT
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_MLKEM) && (MP_CRYPTO_MLKEM_SS > MP_CRYPTO_KEM_SS_MAX)
		#undef MP_CRYPTO_KEM_SS_MAX
		#define MP_CRYPTO_KEM_SS_MAX MP_CRYPTO_MLKEM_SS
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_MLKEM) && (MP_CRYPTO_MLKEM_SEED > MP_CRYPTO_KEM_SEED_MAX)
		#undef MP_CRYPTO_KEM_SEED_MAX
		#define MP_CRYPTO_KEM_SEED_MAX MP_CRYPTO_MLKEM_SEED
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_MLKEM) && (MP_CRYPTO_MLKEM_COINS > MP_CRYPTO_KEM_COINS_MAX)
		#undef MP_CRYPTO_KEM_COINS_MAX
		#define MP_CRYPTO_KEM_COINS_MAX MP_CRYPTO_MLKEM_COINS
	#endif

	#if defined(SUPPORT_COMMON_CRYPTO_KEM_HQC) && (MP_CRYPTO_HQC_PRIV > MP_CRYPTO_KEM_PRIV_MAX)
		#undef MP_CRYPTO_KEM_PRIV_MAX
		#define MP_CRYPTO_KEM_PRIV_MAX MP_CRYPTO_HQC_PRIV
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_HQC) && (MP_CRYPTO_HQC_PUB > MP_CRYPTO_KEM_PUB_MAX)
		#undef MP_CRYPTO_KEM_PUB_MAX
		#define MP_CRYPTO_KEM_PUB_MAX MP_CRYPTO_HQC_PUB
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_HQC) && (MP_CRYPTO_HQC_CT > MP_CRYPTO_KEM_CT_MAX)
		#undef MP_CRYPTO_KEM_CT_MAX
		#define MP_CRYPTO_KEM_CT_MAX MP_CRYPTO_HQC_CT
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_HQC) && (MP_CRYPTO_HQC_SS > MP_CRYPTO_KEM_SS_MAX)
		#undef MP_CRYPTO_KEM_SS_MAX
		#define MP_CRYPTO_KEM_SS_MAX MP_CRYPTO_HQC_SS
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_HQC) && (MP_CRYPTO_HQC_SEED > MP_CRYPTO_KEM_SEED_MAX)
		#undef MP_CRYPTO_KEM_SEED_MAX
		#define MP_CRYPTO_KEM_SEED_MAX MP_CRYPTO_HQC_SEED
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_HQC) && (MP_CRYPTO_HQC_COINS > MP_CRYPTO_KEM_COINS_MAX)
		#undef MP_CRYPTO_KEM_COINS_MAX
		#define MP_CRYPTO_KEM_COINS_MAX MP_CRYPTO_HQC_COINS
	#endif

	#if defined(SUPPORT_COMMON_CRYPTO_KEM_RSAKEM) && (MP_CRYPTO_RSAKEM_PRIV > MP_CRYPTO_KEM_PRIV_MAX)
		#undef MP_CRYPTO_KEM_PRIV_MAX
		#define MP_CRYPTO_KEM_PRIV_MAX MP_CRYPTO_RSAKEM_PRIV
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_RSAKEM) && (MP_CRYPTO_RSAKEM_PUB > MP_CRYPTO_KEM_PUB_MAX)
		#undef MP_CRYPTO_KEM_PUB_MAX
		#define MP_CRYPTO_KEM_PUB_MAX MP_CRYPTO_RSAKEM_PUB
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_RSAKEM) && (MP_CRYPTO_RSAKEM_CT > MP_CRYPTO_KEM_CT_MAX)
		#undef MP_CRYPTO_KEM_CT_MAX
		#define MP_CRYPTO_KEM_CT_MAX MP_CRYPTO_RSAKEM_CT
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_RSAKEM) && (MP_CRYPTO_RSAKEM_SS > MP_CRYPTO_KEM_SS_MAX)
		#undef MP_CRYPTO_KEM_SS_MAX
		#define MP_CRYPTO_KEM_SS_MAX MP_CRYPTO_RSAKEM_SS
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_RSAKEM) && (MP_CRYPTO_RSAKEM_SEED > MP_CRYPTO_KEM_SEED_MAX)
		#undef MP_CRYPTO_KEM_SEED_MAX
		#define MP_CRYPTO_KEM_SEED_MAX MP_CRYPTO_RSAKEM_SEED
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_RSAKEM) && (MP_CRYPTO_RSAKEM_COINS > MP_CRYPTO_KEM_COINS_MAX)
		#undef MP_CRYPTO_KEM_COINS_MAX
		#define MP_CRYPTO_KEM_COINS_MAX MP_CRYPTO_RSAKEM_COINS
	#endif

	#if defined(SUPPORT_COMMON_CRYPTO_KEM_FRODO) && (MP_CRYPTO_FRODO_PRIV > MP_CRYPTO_KEM_PRIV_MAX)
		#undef MP_CRYPTO_KEM_PRIV_MAX
		#define MP_CRYPTO_KEM_PRIV_MAX MP_CRYPTO_FRODO_PRIV
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_FRODO) && (MP_CRYPTO_FRODO_PUB > MP_CRYPTO_KEM_PUB_MAX)
		#undef MP_CRYPTO_KEM_PUB_MAX
		#define MP_CRYPTO_KEM_PUB_MAX MP_CRYPTO_FRODO_PUB
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_FRODO) && (MP_CRYPTO_FRODO_CT > MP_CRYPTO_KEM_CT_MAX)
		#undef MP_CRYPTO_KEM_CT_MAX
		#define MP_CRYPTO_KEM_CT_MAX MP_CRYPTO_FRODO_CT
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_FRODO) && (MP_CRYPTO_FRODO_SS > MP_CRYPTO_KEM_SS_MAX)
		#undef MP_CRYPTO_KEM_SS_MAX
		#define MP_CRYPTO_KEM_SS_MAX MP_CRYPTO_FRODO_SS
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_FRODO) && (MP_CRYPTO_FRODO_SEED > MP_CRYPTO_KEM_SEED_MAX)
		#undef MP_CRYPTO_KEM_SEED_MAX
		#define MP_CRYPTO_KEM_SEED_MAX MP_CRYPTO_FRODO_SEED
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_FRODO) && (MP_CRYPTO_FRODO_COINS > MP_CRYPTO_KEM_COINS_MAX)
		#undef MP_CRYPTO_KEM_COINS_MAX
		#define MP_CRYPTO_KEM_COINS_MAX MP_CRYPTO_FRODO_COINS
	#endif

	#if defined(SUPPORT_COMMON_CRYPTO_KEM_P256) && (MP_CRYPTO_P256_PRIV > MP_CRYPTO_KEM_PRIV_MAX)
		#undef MP_CRYPTO_KEM_PRIV_MAX
		#define MP_CRYPTO_KEM_PRIV_MAX MP_CRYPTO_P256_PRIV
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_P256) && (MP_CRYPTO_P256_PUB > MP_CRYPTO_KEM_PUB_MAX)
		#undef MP_CRYPTO_KEM_PUB_MAX
		#define MP_CRYPTO_KEM_PUB_MAX MP_CRYPTO_P256_PUB
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_P256) && (MP_CRYPTO_P256_CT > MP_CRYPTO_KEM_CT_MAX)
		#undef MP_CRYPTO_KEM_CT_MAX
		#define MP_CRYPTO_KEM_CT_MAX MP_CRYPTO_P256_CT
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_P256) && (MP_CRYPTO_P256_SS > MP_CRYPTO_KEM_SS_MAX)
		#undef MP_CRYPTO_KEM_SS_MAX
		#define MP_CRYPTO_KEM_SS_MAX MP_CRYPTO_P256_SS
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_P256) && (MP_CRYPTO_P256_SEED > MP_CRYPTO_KEM_SEED_MAX)
		#undef MP_CRYPTO_KEM_SEED_MAX
		#define MP_CRYPTO_KEM_SEED_MAX MP_CRYPTO_P256_SEED
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_KEM_P256) && (MP_CRYPTO_P256_COINS > MP_CRYPTO_KEM_COINS_MAX)
		#undef MP_CRYPTO_KEM_COINS_MAX
		#define MP_CRYPTO_KEM_COINS_MAX MP_CRYPTO_P256_COINS
	#endif

	typedef struct mp_crypto_kem_algo_s mp_crypto_kem_algo_t;

	/** one algorithm of the build */
	struct mp_crypto_kem_algo_s {
		/** module name, "MLKEM" */
		const char *name;
		/** display name, "ML-KEM" */
		const char *label;
		unsigned int privSize;
		unsigned int pubSize;
		unsigned int ctSize;
		unsigned int ssSize;
		unsigned int seedSize;
		unsigned int coinsSize;

		/*
		 * Every buffer has a size. pub, priv and ct are inputs of exactly
		 * pubSize, privSize and ctSize bytes; an output buffer holds at least
		 * the algorithm's size. Otherwise nothing is written and the call
		 * returns FALSE, 0 or NO. decaps takes priv writable: with
		 * MP_CRYPTO_SCA a masked key gets new shares at every call. An
		 * algorithm with no masked key only reads it.
		 */
		mp_ret_t (*keypair)(const void *seed, unsigned int seedlen, void *priv, unsigned int privsize, void *pub, unsigned int pubsize);
		unsigned int (*encaps)(const void *pub, unsigned int publen, const void *coins, unsigned int coinslen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize);
		mp_bool_t (*decaps)(void *priv, unsigned int privlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
		/**
		 * Fuse path of decapsulation. wrapped is that algorithm's blob.
		 * YES and a shared secret, or NO when this series has no such accelerator.
		 */
		mp_bool_t (*decaps_fuse)(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
		/** Encapsulation that draws its own coins. NULL: the dispatcher draws coinsSize bytes. */
		unsigned int (*encaps_rng)(const void *pub, unsigned int publen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize);
	};

	/** @} */

	int mp_crypto_kem_count(void);
	const mp_crypto_kem_algo_t *mp_crypto_kem_at(int index);
	/** "MLKEM", "ml-kem"...; NULL when the build does not carry it */
	const mp_crypto_kem_algo_t *mp_crypto_kem_find(const char *name);

	/**
	 * FALSE when name is unknown, the seed is too short, or privsize or
	 * pubsize is below the algorithm's size.
	 */
	mp_ret_t mp_crypto_kem_keypair(const char *name, const void *seed, unsigned int seedlen, void *priv, unsigned int privsize, void *pub, unsigned int pubsize);
	/**
	 * Ciphertext bytes written into ct, or 0. ss receives ssSize bytes.
	 * coins is the algorithm's explicit randomness, so a test can replay it.
	 * 0 also when publen is not pubSize or sssize, ctsize is short.
	 */
	unsigned int mp_crypto_kem_encaps(const char *name, const void *pub, unsigned int publen, const void *coins, unsigned int coinslen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize);
	/**
	 * mp_crypto_kem_encaps() with coins from the RNG: the caller never holds
	 * them. ML-KEM, FrodoKEM and HQC keep them in shares under
	 * MP_CRYPTO_SCA_ENCAPS. 0 also when the draw fails or the build has no RNG.
	 */
	unsigned int mp_crypto_kem_encaps_rng(const char *name, const void *pub, unsigned int publen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize);
	/**
	 * YES when priv and ct have the algorithm's lengths and sssize is enough.
	 * ss is always written in that case. A ciphertext that fails the check
	 * still returns YES: ss is then the rejection secret, and the work does
	 * not depend on which one it was.
	 */
	mp_bool_t mp_crypto_kem_decaps(const char *name, void *priv, unsigned int privlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
	/**
	 * mp_crypto_kem_decaps() on a copy: priv is copied to priv_out, which
	 * receives the refreshed key, and priv is never written. For two
	 * persistent slots: switch to priv_out only after YES.
	 */
	mp_bool_t mp_crypto_kem_decaps_to(const char *name, const void *priv, unsigned int privlen, void *priv_out, unsigned int privoutsize, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
	/**
	 * Shared secret from a fuse slot. An algorithm with no accelerator prints once and returns NO.
	 */
	mp_bool_t mp_crypto_kem_decaps_fuse(const char *name, const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);

	#ifdef SUPPORT_COMMON_CRYPTO_KDF_HKDF
		/** five bytes: "KEM" and the two-byte identifier */
		#define MP_CRYPTO_DHKEM_SUITE 5
		/** longest Diffie-Hellman shared secret ExtractAndExpand accepts */
		#define MP_CRYPTO_DHKEM_DH_MAX 128
		/** longest kem_context: ephemeral public key concatenated with the recipient public key */
		#define MP_CRYPTO_DHKEM_CONTEXT_MAX 160

		/**
		 * ExtractAndExpand from RFC 9180. hash is a name of HASH.
		 * suite is "KEM" followed by the identifier, for example 0x0020 for X25519.
		 * Writes ssLen bytes and returns ssLen, or 0 when hash is absent or a length does not fit.
		 */
		unsigned int mp_crypto_dhkem(uint8_t *ss, unsigned int ssLen, const char *hash, const uint8_t suite[MP_CRYPTO_DHKEM_SUITE], const uint8_t *dh, unsigned int dhLen, const uint8_t *kem_context, unsigned int contextLen);
	#endif

#endif
#endif
