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
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_MAYO

#ifndef _HAVE_MP_COMMON_MAYO_H
	#define _HAVE_MP_COMMON_MAYO_H

	/**
	 * @defgroup mpCommonMayo
	 * @{
	 */

	/* MAYO (Beullens), round-3 specification, 31 August 2026.
	 * One parameter set per build, MP_CRYPTO_MAYO_SET = 1, 2, 3 or 5.
	 * GF(16) = GF(2)[x]/(x^4+x+1), low bit the constant term.
	 * Sizes in bytes, (secret, public, signature):
	 *   MAYO_1  24, 1456, 464
	 *   MAYO_2  24, 2928, 239
	 *   MAYO_3  32, 2986, 681
	 *   MAYO_5  40, 5554, 964
	 * The stored secret is the compact seed. With MP_CRYPTO_SCA it is two
	 * Boolean shares and MP_CRYPTO_MAYO_PRIV is twice the compact length.
	 * MP_CRYPTO_MAYO_SK_SIZE stays the compact length either way.
	 * Field multiply is arithmetic. A secret nibble never indexes a table.
	 * mp_crypto_mayo_sign() draws the spec's randomizer R from the RNG when
	 * that module is linked and MP_CRYPTO_MAYO_DETERMINISTIC is off. Otherwise
	 * R is the zero string, which is the spec's deterministic salt. A failed
	 * draw writes nothing. Missing mask entropy does the same and does not
	 * run the unmasked algorithm. */

	#ifndef MP_CRYPTO_MAYO_SET
		#define MP_CRYPTO_MAYO_SET 1
	#endif

	#ifndef MP_CRYPTO_MAYO_SLOTS
		#define MP_CRYPTO_MAYO_SLOTS 1
	#endif

	#define MP_CRYPTO_MAYO_PK_SEED 16u

	#if MP_CRYPTO_MAYO_SET == 1
		#define MP_CRYPTO_MAYO_N       88u
		#define MP_CRYPTO_MAYO_M       80u
		#define MP_CRYPTO_MAYO_O       8u
		#define MP_CRYPTO_MAYO_K       10u
		#define MP_CRYPTO_MAYO_SALT    24u
		#define MP_CRYPTO_MAYO_DIGEST  32u
		#define MP_CRYPTO_MAYO_SK_SIZE 24u
		#define MP_CRYPTO_MAYO_PK_SIZE 1456u
		#define MP_CRYPTO_MAYO_SIG_SIZE 464u
	#elif MP_CRYPTO_MAYO_SET == 2
		#define MP_CRYPTO_MAYO_N       86u
		#define MP_CRYPTO_MAYO_M       64u
		#define MP_CRYPTO_MAYO_O       13u
		#define MP_CRYPTO_MAYO_K       5u
		#define MP_CRYPTO_MAYO_SALT    24u
		#define MP_CRYPTO_MAYO_DIGEST  32u
		#define MP_CRYPTO_MAYO_SK_SIZE 24u
		#define MP_CRYPTO_MAYO_PK_SIZE 2928u
		#define MP_CRYPTO_MAYO_SIG_SIZE 239u
	#elif MP_CRYPTO_MAYO_SET == 3
		#define MP_CRYPTO_MAYO_N       118u
		#define MP_CRYPTO_MAYO_M       108u
		#define MP_CRYPTO_MAYO_O       10u
		#define MP_CRYPTO_MAYO_K       11u
		#define MP_CRYPTO_MAYO_SALT    32u
		#define MP_CRYPTO_MAYO_DIGEST  48u
		#define MP_CRYPTO_MAYO_SK_SIZE 32u
		#define MP_CRYPTO_MAYO_PK_SIZE 2986u
		#define MP_CRYPTO_MAYO_SIG_SIZE 681u
	#elif MP_CRYPTO_MAYO_SET == 5
		#define MP_CRYPTO_MAYO_N       154u
		#define MP_CRYPTO_MAYO_M       142u
		#define MP_CRYPTO_MAYO_O       12u
		#define MP_CRYPTO_MAYO_K       12u
		#define MP_CRYPTO_MAYO_SALT    40u
		#define MP_CRYPTO_MAYO_DIGEST  64u
		#define MP_CRYPTO_MAYO_SK_SIZE 40u
		#define MP_CRYPTO_MAYO_PK_SIZE 5554u
		#define MP_CRYPTO_MAYO_SIG_SIZE 964u
	#else
		#error "MP_CRYPTO_MAYO_SET must be 1, 2, 3 or 5"
	#endif

	#define MP_CRYPTO_MAYO_V ((MP_CRYPTO_MAYO_N) - (MP_CRYPTO_MAYO_O))
	#define MP_CRYPTO_MAYO_KO ((MP_CRYPTO_MAYO_K) * (MP_CRYPTO_MAYO_O))

	#ifdef MP_CRYPTO_SCA
		#define MP_CRYPTO_MAYO_PRIV (2u * MP_CRYPTO_MAYO_SK_SIZE)
	#else
		#define MP_CRYPTO_MAYO_PRIV MP_CRYPTO_MAYO_SK_SIZE
	#endif

	/* Build a key pair. seed is seed_sk, MP_CRYPTO_MAYO_SK_SIZE bytes.
	 * Writes priv (MP_CRYPTO_MAYO_PRIV) and pub (MP_CRYPTO_MAYO_PK_SIZE).
	 * FALSE, and nothing is written, when the seed is the wrong length or,
	 * with MP_CRYPTO_SCA, when the mask entropy is missing. */
	mp_ret_t mp_crypto_mayo_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub);

	/* Signature of msg. Returns MP_CRYPTO_MAYO_SIG_SIZE, or 0 when it cannot
	 * sign. With MP_CRYPTO_SCA a successful call writes refreshed shares back
	 * through priv once. No entropy leaves priv and sig untouched. */
	unsigned int mp_crypto_mayo_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig);

	/* Sign into a second key buffer. priv is not written. priv_out receives
	 * the refreshed shares, or a copy when MP_CRYPTO_SCA is off. The buffers
	 * do not overlap. Returns the signature size, or 0, and on failure
	 * priv_out and sig are not written. */
	unsigned int mp_crypto_mayo_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig);

	/* YES when the signature checks, NO otherwise. */
	mp_bool_t mp_crypto_mayo_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen);

	/** @} */
#endif
#endif
