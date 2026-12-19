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

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_FNDSA

#ifndef _HAVE_MP_COMMON_CRYPTO_SIGN_FNDSA_H
	#define _HAVE_MP_COMMON_CRYPTO_SIGN_FNDSA_H

	#ifndef MP_CRYPTO_FNDSA_LEVEL
		#define MP_CRYPTO_FNDSA_LEVEL 1
	#endif

	#if MP_CRYPTO_FNDSA_LEVEL == 1
		#define MP_CRYPTO_FNDSA_LOGN 9
		#define MP_CRYPTO_FNDSA_N 512
		#define MP_CRYPTO_FNDSA_PK_SIZE 897
		#define MP_CRYPTO_FNDSA_SK_SIZE 1281
		#define MP_CRYPTO_FNDSA_SIG_SIZE 666
		#define MP_CRYPTO_FNDSA_NAME "FN-DSA-512"
	#elif MP_CRYPTO_FNDSA_LEVEL == 5
		#define MP_CRYPTO_FNDSA_LOGN 10
		#define MP_CRYPTO_FNDSA_N 1024
		#define MP_CRYPTO_FNDSA_PK_SIZE 1793
		#define MP_CRYPTO_FNDSA_SK_SIZE 2305
		#define MP_CRYPTO_FNDSA_SIG_SIZE 1280
		#define MP_CRYPTO_FNDSA_NAME "FN-DSA-1024"
	#else
		#error MP_CRYPTO_FNDSA_LEVEL must be 1 or 5
	#endif

	/** Key generation seed. The reference absorbs 48 bytes into SHAKE-256. */
	#define MP_CRYPTO_FNDSA_SEED 48
	#define MP_CRYPTO_FNDSA_NONCE 40

	/**
	 * Stored secret key. Without MP_CRYPTO_SCA this is the Falcon encoding
	 * (header 0x50+logn, then f, g, F). With MP_CRYPTO_SCA the header stays
	 * in the clear and each coefficient of f, g and F is two int16 arithmetic
	 * shares modulo 2^16, little-endian: share 0 of the polynomial, then
	 * share 1. Size 1 + 12*n.
	 */
	#ifdef MP_CRYPTO_SCA
		#define MP_CRYPTO_FNDSA_PRIV (1 + 12 * MP_CRYPTO_FNDSA_N)
	#else
		#define MP_CRYPTO_FNDSA_PRIV MP_CRYPTO_FNDSA_SK_SIZE
	#endif

	/**
	 * Key pair from a 48-byte seed. seedlen must be exactly
	 * MP_CRYPTO_FNDSA_SEED. The public key is the Falcon encoding
	 * (header 0x00+logn, then h in 14 bits). FALSE, and nothing written,
	 * when the seed length is wrong, a pointer is missing, or, with
	 * MP_CRYPTO_SCA, mask entropy is missing.
	 */
	mp_ret_t mp_crypto_fndsa_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub);

	/**
	 * Signature of MP_CRYPTO_FNDSA_SIG_SIZE bytes: header 0x30+logn, 40-byte
	 * nonce, compressed s2, zero pad. With MP_CRYPTO_FNDSA_DETERMINISTIC the
	 * nonce and the sampler seed are SHAKE-256(0x00 || secret key || message || attempt),
	 * attempt a single byte starting at 0. A body that does not fit the pad is retried.
	 * Otherwise both come from the RNG; a missing RNG, or a failed draw,
	 * returns 0 and writes nothing. With MP_CRYPTO_SCA a successful call
	 * refreshes the shares and writes them back once. Returns the size, or 0.
	 */
	unsigned int mp_crypto_fndsa_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig);

	/**
	 * Same signature as mp_crypto_fndsa_sign. priv is not written. priv_out
	 * receives the refreshed shares, or a copy of priv when MP_CRYPTO_SCA is
	 * off. priv, priv_out and sig must not overlap. Returns the size, or 0,
	 * and on 0 neither priv_out nor sig is written.
	 */
	unsigned int mp_crypto_fndsa_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig);

	/**
	 * YES when sig is exactly MP_CRYPTO_FNDSA_SIG_SIZE bytes, the header and
	 * the trailing pad are valid, and s1, s2 is short. The signature and the
	 * public key are public.
	 */
	mp_bool_t mp_crypto_fndsa_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen);

#endif
#endif
