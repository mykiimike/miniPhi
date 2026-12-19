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
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP256R1

#ifndef _HAVE_MP_COMMON_ECDSA_BRAINPOOLP256R1_H
	#define _HAVE_MP_COMMON_ECDSA_BRAINPOOLP256R1_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonEcdsaBrainpoolP256r1
	 * @{
	 */

	/** Workspaces. A caller waits when every one is held on another core. */
	#ifndef MP_CRYPTO_ECDSA_BRAINPOOLP256R1_SLOTS
		#define MP_CRYPTO_ECDSA_BRAINPOOLP256R1_SLOTS 1
	#endif

	#define MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PUB 64
	#define MP_CRYPTO_ECDSA_BRAINPOOLP256R1_SIG 64
	#ifdef MP_CRYPTO_SCA
		/* d0, d1 (additive mod n), x0, x1 (Boolean shares of the 32-byte encoding), then the public key */
		#define MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PRIV (32 + 32 + 32 + 32 + MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PUB)
	#else
		#define MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PRIV 32
	#endif

	/** @} */

	/**
	 * seedlen is at least 32. 32..39 bytes use the first 32, reduced mod n.
	 * 40 or more use the first min(seedlen, 64) bytes as a big-endian integer
	 * mod n. FALSE when shorter, when the result is 0, or when mask entropy
	 * is missing. With MP_CRYPTO_SCA, priv is the masked layout. The seed is
	 * split into Boolean shares before the reduction. Overlapping priv and
	 * pub are refused without writing either output.
	 */
	mp_ret_t mp_crypto_ecdsa_brainpoolp256r1_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub);
	/**
	 * 32-byte scalar in, stored key out. FALSE, and priv is not written, when
	 * the scalar is 0 or not below n, or when mask entropy is missing.
	 * With MP_CRYPTO_SCA the scalar is split into Boolean shares first.
	 */
	mp_ret_t mp_crypto_ecdsa_brainpoolp256r1_priv_import(const void *raw32, void *priv);
	/**
	 * Stored key in, 32-byte scalar out. With MP_CRYPTO_SCA the additive
	 * shares are added mod n. The export buffer must not overlap priv;
	 * in the unprotected build an identical buffer is a validated no-op.
	 */
	mp_ret_t mp_crypto_ecdsa_brainpoolp256r1_priv_export(const void *priv, void *raw32);
	/**
	 * Writes the public key, or FALSE and writes nothing when the scalar is
	 * unusable or the buffers overlap. With MP_CRYPTO_SCA this copies the
	 * public key stored in priv.
	 */
	mp_ret_t mp_crypto_ecdsa_brainpoolp256r1_public(const void *priv, void *pub);
	/**
	 * Writes 64 bytes and returns 64, or 0 and writes nothing when the key is
	 * not usable, sig overlaps priv, or verify-after-sign rejects the signature.
	 * The nonce is RFC 6979 with HMAC-SHA-256. Without the deterministic
	 * switch, 32 RNG bytes are the section 3.6 additional input when that
	 * draw succeeds; a failed draw keeps pure RFC 6979. With MP_CRYPTO_SCA
	 * the nonce stays in shares, the point is k0*G + k1*G, and the inversion
	 * opens (k0+k1)*b rather than k. On success the refreshed shares are
	 * written back. No mask entropy returns 0 and leaves priv and sig as they were.
	 */
	unsigned int mp_crypto_ecdsa_brainpoolp256r1_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig);
	/**
	 * Same signature as mp_crypto_ecdsa_brainpoolp256r1_sign(). priv is not written.
	 * The new key bytes go to priv_out only after signing succeeds: a copy
	 * without MP_CRYPTO_SCA, the refreshed shares with it. Returns 0,
	 * writing neither output, on failure.
	 */
	unsigned int mp_crypto_ecdsa_brainpoolp256r1_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig);
	/**
	 * Raw x||y, r||s. The public point goes through SEC1's cofactor-1 checks
	 * (range and curve equation; not the point at infinity, which this
	 * encoding cannot represent). r and s must sit in 1..n-1. Both s and
	 * n-s verify.
	 */
	mp_bool_t mp_crypto_ecdsa_brainpoolp256r1_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen);

#endif
#endif
