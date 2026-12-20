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
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_MLDSA

#ifndef _HAVE_MP_COMMON_MLDSA_H
	#define _HAVE_MP_COMMON_MLDSA_H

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
	 * @defgroup mpCommonMldsa
	 * @{
	 */

	/* ML-DSA (FIPS 204). The security level is a build setting picked by
	 * MP_CRYPTO_MLDSA_LEVEL (2, 3 or 5). Common to all levels: q = 8380417, n = 256,
	 * the 512th root of unity zeta = 1753, d = 13 (dropped bits). Sizes:
	 *   level 2 (ML-DSA-44): k=4, l=4, eta=2, tau=39, pk=1312, sk=2560, sig=2420
	 *   level 3 (ML-DSA-65): k=6, l=5, eta=4, tau=49, pk=1952, sk=4032, sig=3309
	 *   level 5 (ML-DSA-87): k=8, l=7, eta=2, tau=60, pk=2592, sk=4896, sig=4627
	 * Signing uses Montgomery reduction and branch-free Power2Round, Decompose
	 * and norm checks, so those steps do not branch on a secret coefficient.
	 * The rejection decision is public. ExpandA, the zeta table and SampleInBall
	 * follow public data and may take variable time. That this survives
	 * compilation depends on the target. mp_crypto_mldsa_sign() is hedged
	 * unless the build has no RNG or MP_CRYPTO_MLDSA_DETERMINISTIC is set.
	 * With MP_CRYPTO_SCA the stored key is masked (MP_CRYPTO_MLDSA_PRIV).
	 * MP_CRYPTO_MLDSA_SK_SIZE stays the FIPS 204 encoding length.
	 * Signing and key generation are first-order masked and return 0 or
	 * FALSE, writing nothing, when the mask entropy is missing. A successful
	 * signature refreshes the shares and writes them back once. */

	#define MP_CRYPTO_MLDSA_Q    8380417
	#define MP_CRYPTO_MLDSA_N    256
	#define MP_CRYPTO_MLDSA_ZETA 1753
	#define MP_CRYPTO_MLDSA_D    13

	#if !defined(MP_CRYPTO_MLDSA_LEVEL)
		#define MP_CRYPTO_MLDSA_LEVEL 2
	#endif

	/* Workspaces. One keeps every caller in turn; a caller never fails
	 * for lack of one, it waits. Two cores may hold two slots at once. */
	#ifndef MP_CRYPTO_MLDSA_SLOTS
		#define MP_CRYPTO_MLDSA_SLOTS 1
	#endif

	#if MP_CRYPTO_MLDSA_LEVEL == 2
		#define MP_CRYPTO_MLDSA_K    4
		#define MP_CRYPTO_MLDSA_L    4
		#define MP_CRYPTO_MLDSA_ETA  2
		#define MP_CRYPTO_MLDSA_TAU  39
		#define MP_CRYPTO_MLDSA_BETA 78
		#define MP_CRYPTO_MLDSA_GAMMA1  131072        /* 2^17  */
		#define MP_CRYPTO_MLDSA_GAMMA2  95232         /* (q-1)/88 */
		#define MP_CRYPTO_MLDSA_OMEGA 80
		#define MP_CRYPTO_MLDSA_LAMBDA 128
		#define MP_CRYPTO_MLDSA_PK_SIZE  1312
		#define MP_CRYPTO_MLDSA_SK_SIZE  2560
		#define MP_CRYPTO_MLDSA_SIG_SIZE 2420
	#elif MP_CRYPTO_MLDSA_LEVEL == 3
		#define MP_CRYPTO_MLDSA_K    6
		#define MP_CRYPTO_MLDSA_L    5
		#define MP_CRYPTO_MLDSA_ETA  4
		#define MP_CRYPTO_MLDSA_TAU  49
		#define MP_CRYPTO_MLDSA_BETA 196
		#define MP_CRYPTO_MLDSA_GAMMA1  524288        /* 2^19  */
		#define MP_CRYPTO_MLDSA_GAMMA2  261888        /* (q-1)/32 */
		#define MP_CRYPTO_MLDSA_OMEGA 55
		#define MP_CRYPTO_MLDSA_LAMBDA 192
		#define MP_CRYPTO_MLDSA_PK_SIZE  1952
		#define MP_CRYPTO_MLDSA_SK_SIZE  4032
		#define MP_CRYPTO_MLDSA_SIG_SIZE 3309
	#elif MP_CRYPTO_MLDSA_LEVEL == 5
		#define MP_CRYPTO_MLDSA_K    8
		#define MP_CRYPTO_MLDSA_L    7
		#define MP_CRYPTO_MLDSA_ETA  2
		#define MP_CRYPTO_MLDSA_TAU  60
		#define MP_CRYPTO_MLDSA_BETA 120
		#define MP_CRYPTO_MLDSA_GAMMA1  524288        /* 2^19  */
		#define MP_CRYPTO_MLDSA_GAMMA2  261888        /* (q-1)/32 */
		#define MP_CRYPTO_MLDSA_OMEGA 75
		#define MP_CRYPTO_MLDSA_LAMBDA 256
		#define MP_CRYPTO_MLDSA_PK_SIZE  2592
		#define MP_CRYPTO_MLDSA_SK_SIZE  4896
		#define MP_CRYPTO_MLDSA_SIG_SIZE 4627
	#else
		#error "MP_CRYPTO_MLDSA_LEVEL must be 2, 3 or 5"
	#endif

	/* c~ hash length: ceil(lambda/4) bytes. */
	#define MP_CRYPTO_MLDSA_CHASH  (MP_CRYPTO_MLDSA_LAMBDA / 4)

	/* FIPS 204 secret-key encoding. MP_CRYPTO_MLDSA_SK_SIZE is that length
	 * with and without MP_CRYPTO_SCA. MP_CRYPTO_MLDSA_PRIV is what a caller
	 * stores: the FIPS encoding when MP_CRYPTO_SCA is off. q < 2^24, so with
	 * MP_CRYPTO_SCA each arithmetic share is 3 little-endian bytes in [0, q),
	 * the same idea as ML-KEM's 12-bit shares. Layout:
	 *   rho[32] || K0[32] || K1[32] || tr[64]
	 *   || s1_0 || s1_1 || s2_0 || s2_1 || t0_0 || t0_1
	 * K0 and K1 are Boolean shares. s1, s2 and t0 are arithmetic shares mod q
	 * of the centered coefficient. rho and tr are public. */
	#define MP_CRYPTO_MLDSA_SHARE24 3u
	#define MP_CRYPTO_MLDSA_S1_N (MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N)
	#define MP_CRYPTO_MLDSA_S2_N (MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N)
	#define MP_CRYPTO_MLDSA_T0_N (MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N)
	#define MP_CRYPTO_MLDSA_SEC_N (MP_CRYPTO_MLDSA_S1_N + MP_CRYPTO_MLDSA_S2_N + MP_CRYPTO_MLDSA_T0_N)
	#ifdef MP_CRYPTO_SCA
		#define MP_CRYPTO_MLDSA_PRIV (32u + 64u + 64u + (2u * MP_CRYPTO_MLDSA_SHARE24 * MP_CRYPTO_MLDSA_SEC_N))
	#else
		#define MP_CRYPTO_MLDSA_PRIV MP_CRYPTO_MLDSA_SK_SIZE
	#endif

	/* Build a key pair from 32 bytes of entropy. Writes priv (MP_CRYPTO_MLDSA_PRIV)
	 * and pub (MP_CRYPTO_MLDSA_PK_SIZE). Returns FALSE on a bad seed, or, with
	 * MP_CRYPTO_SCA, when the mask entropy is missing. On FALSE nothing is written. */
	mp_ret_t mp_crypto_mldsa_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub);

	/* Hedged signature. Draws rnd from the RNG when that module is linked and
	 * MP_CRYPTO_MLDSA_DETERMINISTIC is off; otherwise rnd is 0. Returns 0 when
	 * the draw fails. Writes MP_CRYPTO_MLDSA_SIG_SIZE bytes and returns the size.
	 * With MP_CRYPTO_SCA, priv is MP_CRYPTO_MLDSA_PRIV bytes. A successful call
	 * writes refreshed shares back through priv once. No entropy leaves priv
	 * and sig untouched. */
	unsigned int mp_crypto_mldsa_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig);
	/**
	 * Hedged signature into a second key buffer. priv is not written.
	 * priv_out receives the refreshed shares, or a copy when MP_CRYPTO_SCA is off.
	 * The two buffers do not overlap. Returns the signature size, or 0 on failure,
	 * and on failure priv_out and sig are not written.
	 */
	unsigned int mp_crypto_mldsa_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig);
	/**
	 * Sign_internal with an explicit 32-byte rnd. Thirty-two zero bytes is the
	 * deterministic signature. Returns the signature size, or 0 on failure.
	 * With MP_CRYPTO_SCA the same write-back rule as mp_crypto_mldsa_sign applies.
	 */
	unsigned int mp_crypto_mldsa_sign_rnd(const void *priv, const void *msg, unsigned int len, const uint8_t rnd[32], uint8_t *sig);
	#ifdef MP_CRYPTO_SCA
	/**
	 * FIPS 204 secret key to the masked layout. Shares are freshly drawn.
	 * @param[in] fips MP_CRYPTO_MLDSA_SK_SIZE bytes
	 * @param[in] fipslen Length of fips, exactly MP_CRYPTO_MLDSA_SK_SIZE
	 * @param[out] priv Masked key
	 * @param[in] privsize Bytes available at priv, at least MP_CRYPTO_MLDSA_PRIV
	 * @return FALSE, and priv is not written, when a size is wrong, a pointer is missing, or no entropy is available
	 */
	mp_ret_t mp_crypto_mldsa_priv_import(const void *fips, unsigned int fipslen, void *priv, unsigned int privsize);
	/**
	 * Masked secret key to the FIPS 204 layout. The two shares of each coefficient are added mod q and the two shares of K are xored: that recombination is the point of export.
	 * @param[in] priv MP_CRYPTO_MLDSA_PRIV bytes
	 * @param[in] privlen Length of priv, exactly MP_CRYPTO_MLDSA_PRIV
	 * @param[out] fips Standard key
	 * @param[in] fipssize Bytes available at fips, at least MP_CRYPTO_MLDSA_SK_SIZE
	 * @return FALSE, and fips is not written, when a size is wrong, a pointer is missing, or no entropy is available
	 */
	mp_ret_t mp_crypto_mldsa_priv_export(const void *priv, unsigned int privlen, void *fips, unsigned int fipssize);
	#endif
	/**
	 * Role MP_CRYPTO_FUSE_MLDSA. wrapped is the blob the series arch defines.
	 * Returns the signature size, or 0 when this series has no ML-DSA accelerator.
	 */
	unsigned int mp_crypto_mldsa_sign_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig);
	#ifdef MP_ARCH_MLDSA
		unsigned int mp_arch_mldsa_sign_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig);
	#endif

	/* Returns YES if the signature verifies, NO otherwise. */
	mp_bool_t mp_crypto_mldsa_verify(const void *pub, const void *msg, unsigned int len,
		const void *sig, unsigned int siglen);

	/** @}*/
#endif
#endif
