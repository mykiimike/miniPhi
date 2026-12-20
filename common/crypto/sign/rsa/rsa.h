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
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_RSA

#ifndef _HAVE_MP_COMMON_RSA_H
	#define _HAVE_MP_COMMON_RSA_H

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
	 * @defgroup mpCommonRsa
	 * @{
	 */

	#ifndef MP_CRYPTO_RSA_BITS
		#error MP_CRYPTO_RSA_BITS is missing
	#endif
	#if MP_CRYPTO_RSA_BITS < 3072
		#error RSA modulus is below 3072 bits
	#endif
	#if (MP_CRYPTO_RSA_BITS % 64) != 0
		#error RSA modulus must be a multiple of 64 bits
	#endif

	/** modulus bytes, and one prime */
	#define MP_CRYPTO_RSA_MODULUS (MP_CRYPTO_RSA_BITS / 8)
	#define MP_CRYPTO_RSA_PRIME (MP_CRYPTO_RSA_BITS / 16)
	#define MP_CRYPTO_RSA_WMOD (MP_CRYPTO_RSA_BITS / 32)
	#define MP_CRYPTO_RSA_WPRIME (MP_CRYPTO_RSA_BITS / 64)
	#define MP_CRYPTO_RSA_E 4
	/** n || e, e a big-endian 65537 */
	#define MP_CRYPTO_RSA_PUB (MP_CRYPTO_RSA_MODULUS + MP_CRYPTO_RSA_E)
	/** n || e || d || p || q || dp || dq || qinv */
	#define MP_CRYPTO_RSA_PRIV (MP_CRYPTO_RSA_MODULUS + MP_CRYPTO_RSA_E + MP_CRYPTO_RSA_MODULUS + 5 * MP_CRYPTO_RSA_PRIME)
	#define MP_CRYPTO_RSA_SIG MP_CRYPTO_RSA_MODULUS
	/** IV || Y || M || r || box, the wrapped private key a fuse signature takes */
	#define MP_CRYPTO_RSA_FUSE_WRAPPED (16 + 384 + 384 + 384 + 48)

	#define MP_CRYPTO_RSA_OFF_E MP_CRYPTO_RSA_MODULUS
	#define MP_CRYPTO_RSA_OFF_D (MP_CRYPTO_RSA_OFF_E + MP_CRYPTO_RSA_E)
	#define MP_CRYPTO_RSA_OFF_P (MP_CRYPTO_RSA_OFF_D + MP_CRYPTO_RSA_MODULUS)
	#define MP_CRYPTO_RSA_OFF_Q (MP_CRYPTO_RSA_OFF_P + MP_CRYPTO_RSA_PRIME)
	#define MP_CRYPTO_RSA_OFF_DP (MP_CRYPTO_RSA_OFF_Q + MP_CRYPTO_RSA_PRIME)
	#define MP_CRYPTO_RSA_OFF_DQ (MP_CRYPTO_RSA_OFF_DP + MP_CRYPTO_RSA_PRIME)
	#define MP_CRYPTO_RSA_OFF_QINV (MP_CRYPTO_RSA_OFF_DQ + MP_CRYPTO_RSA_PRIME)

	/** Workspaces so operations on different cores run at once. A caller never fails for lack of one; it waits. */
	#ifndef MP_CRYPTO_RSA_SLOTS
		#define MP_CRYPTO_RSA_SLOTS 1
	#endif

	/** @} */

	/**
	 * Two primes of MP_CRYPTO_RSA_BITS / 2, each congruent to 3 (mod 4). seed is
	 * at least 32 bytes and is mixed into the DRBG; the prime bytes also come
	 * from mp_crypto_rng_bytes. FALSE when the seed is short, the RNG is absent
	 * or refuses, or no prime satisfies the FIPS 186-5 A.1.3 checks. Existing
	 * keys are not rewritten. Far too slow for the screen.
	 */
	mp_ret_t mp_crypto_rsa_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub);
	/**
	 * PKCS#1 v1.5 SHA-256. Writes MP_CRYPTO_RSA_SIG bytes and returns that, or 0.
	 * The signature is checked with the public exponent before it is returned.
	 * dp and dq are always blinded with fresh multiples of (p-1) and (q-1),
	 * each mask at least 2^32 and at most 64 bits, scanned at len(p)+64 bits.
	 * Without MP_CRYPTO_SCA the masks come from mp_crypto_rng_bytes; a failed
	 * draw returns 0 and wipes sig, including when base blinding is off.
	 * With MP_CRYPTO_RSA_BLINDING (the default) the base is blinded too; a
	 * missing RNG then returns 0. Turning that setting off signs the message
	 * representative, still with blinded exponents. MP_CRYPTO_SCA keeps base
	 * blinding on and draws r and the masks from one mask generator; no entropy
	 * returns 0. The key layout does not change. The test blinding hook does
	 * not disable exponent blinding. Generated primes are 3 (mod 4), so the
	 * one bit of dp that a multiple of (p-1) cannot hide is the least bit,
	 * and it is 1. A stored prime with v2(p-1) > 1 still exposes the bits
	 * below that valuation: every exponent congruent to dp modulo (p-1)
	 * shares them.
	 */
	unsigned int mp_crypto_rsa_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig);
	#ifdef MP_CRYPTO_RSA_TEST
		/** on is 0 or 1, or -1 to follow MP_CRYPTO_RSA_BLINDING. Host tests only.
		 * Base blinding only. Exponent blinding stays on. Ignored for the base
		 * when MP_CRYPTO_SCA is set: base blinding stays on. */
		void mp_crypto_rsa_test_blinding(int on);
		/** half is 1 or 2 to flip that CRT result, or 0 to leave it. Host tests only. */
		void mp_crypto_rsa_test_fault(int half);
		/** fn replaces mp_crypto_rng_bytes. NULL uses the module, which may be absent. */
		void mp_crypto_rsa_test_random(int (*fn)(uint8_t *, unsigned int));
		/** 1 when p and q pass the top-two-bits, (p-1) mod e != 0 and distance checks. */
		int mp_crypto_rsa_test_pair(const uint32_t *p, const uint32_t *q);
	#endif
	/**
	 * PKCS#1 v1.5 SHA-256 with a wrapped private key. fuse is a slot of role
	 * MP_CRYPTO_FUSE_DS. wrapped is MP_CRYPTO_RSA_FUSE_WRAPPED bytes. The modulus is 3072 bits.
	 * Returns MP_CRYPTO_RSA_SIG, or 0 when the slot or the block refuses.
	 */
	unsigned int mp_crypto_rsa_sign_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig);
	#ifdef MP_ARCH_FUSE
		unsigned int mp_arch_rsa_sign_fuse(unsigned int slot, const void *wrapped, const uint8_t *em, uint8_t *sig);
	#endif
	mp_bool_t mp_crypto_rsa_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen);

#endif
#endif
