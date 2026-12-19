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
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P521

#ifndef _HAVE_MP_COMMON_ECDSA_P521_H
	#define _HAVE_MP_COMMON_ECDSA_P521_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonEcdsaP521
	 * @{
	 */

	/** Workspaces. A caller waits when every one is held on another core. */
	#ifndef MP_CRYPTO_ECDSA_P521_SLOTS
		#define MP_CRYPTO_ECDSA_P521_SLOTS 1
	#endif

	#define MP_CRYPTO_ECDSA_P521_PUB 132
	#define MP_CRYPTO_ECDSA_P521_SIG 132
	#ifdef MP_CRYPTO_SCA
		/* d0, d1 are 17 native limbs (68 bytes). x0, x1 are Boolean shares of the 66-byte encoding, then x||y. */
		#define MP_CRYPTO_ECDSA_P521_PRIV (68 + 68 + 66 + 66 + MP_CRYPTO_ECDSA_P521_PUB)
	#else
		#define MP_CRYPTO_ECDSA_P521_PRIV 66
	#endif

	/** @} */

	/**
	 * seedlen is at least 66. 66..73 bytes use the first 66, reduced mod n.
	 * 74 or more use the first min(seedlen, 132) bytes as a big-endian integer
	 * mod n. A 66-octet integer can exceed 2n, so the reduction is a full
	 * division. FALSE when shorter, when the result is 0, or when mask entropy
	 * is missing. With MP_CRYPTO_SCA, priv is the masked layout. The seed is
	 * split into Boolean shares before the reduction. Overlapping priv and
	 * pub are refused without writing either output.
	 */
	mp_ret_t mp_crypto_ecdsa_p521_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub);
	/**
	 * 66-byte scalar in, stored key out. FALSE, and priv is not written, when
	 * the scalar is 0 or not below n, or when mask entropy is missing.
	 * With MP_CRYPTO_SCA the scalar is split into Boolean shares first.
	 */
	mp_ret_t mp_crypto_ecdsa_p521_priv_import(const void *raw, void *priv);
	/**
	 * Stored key in, 66-byte scalar out. With MP_CRYPTO_SCA the additive
	 * shares are added mod n. The export buffer must not overlap priv;
	 * in the unprotected build an identical buffer is a validated no-op.
	 */
	mp_ret_t mp_crypto_ecdsa_p521_priv_export(const void *priv, void *raw);
	/**
	 * Writes the public key, or FALSE and writes nothing when the scalar is
	 * unusable or the buffers overlap. With MP_CRYPTO_SCA this copies the
	 * public key stored in priv.
	 */
	mp_ret_t mp_crypto_ecdsa_p521_public(const void *priv, void *pub);
	/**
	 * Writes 132 bytes and returns 132, or 0 and writes nothing when the key is
	 * not usable, sig overlaps priv, or MP_CRYPTO_ECDSA_P521_VERIFY_SIGNED rejects the signature.
	 * The nonce is RFC 6979 with HMAC-SHA-512. qlen is 521 and the hash is
	 * 512 bits, so each candidate is the leftmost 521 bits of two blocks.
	 * Without MP_CRYPTO_ECDSA_P521_DETERMINISTIC, 64 RNG bytes are the section
	 * 3.6 additional input when that draw succeeds; a failed draw keeps pure
	 * RFC 6979. With MP_CRYPTO_SCA the nonce stays in shares, the point is
	 * k0*G + k1*G, and the inversion opens (k0+k1)*b rather than k. On
	 * success the refreshed shares are written back. No mask entropy returns
	 * 0 and leaves priv and sig as they were.
	 */
	unsigned int mp_crypto_ecdsa_p521_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig);
	/**
	 * Same signature as mp_crypto_ecdsa_p521_sign(). priv is not written.
	 * The new key bytes go to priv_out only after signing succeeds: a copy
	 * without MP_CRYPTO_SCA, the refreshed shares with it. Returns 0,
	 * writing neither output, on failure.
	 */
	unsigned int mp_crypto_ecdsa_p521_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig);
	/**
	 * Raw x||y, r||s. The public point goes through SEC1's cofactor-1 checks
	 * (range and curve equation; not the point at infinity, which this
	 * encoding cannot represent). r and s must sit in 1..n-1.
	 */
	mp_bool_t mp_crypto_ecdsa_p521_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen);

#endif
#endif
