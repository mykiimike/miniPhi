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
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_SM2

#ifndef _HAVE_MP_COMMON_SM2_H
	#define _HAVE_MP_COMMON_SM2_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonSm2
	 * @{
	 */

	/** Workspaces. A caller waits when every one is held on another core. */
	#ifndef MP_CRYPTO_SM2_SLOTS
		#define MP_CRYPTO_SM2_SLOTS 1
	#endif

	#define MP_CRYPTO_SM2_PUB 64
	#define MP_CRYPTO_SM2_SIG 64
	#ifdef MP_CRYPTO_SCA
		/* d0, d1 (additive mod n), x0, x1 (Boolean shares of the 32-byte encoding), then the public key */
		#define MP_CRYPTO_SM2_PRIV (32 + 32 + 32 + 32 + MP_CRYPTO_SM2_PUB)
	#else
		#define MP_CRYPTO_SM2_PRIV 32
	#endif

	/** @} */

	/**
	 * seedlen is at least 32. 32..39 bytes use the first 32, reduced mod n.
	 * 40 or more use the first min(seedlen, 64) bytes as a big-endian integer
	 * mod n. FALSE when shorter, when the scalar is not in 1..n-2, when the
	 * outputs overlap, or when mask entropy is missing. With MP_CRYPTO_SCA,
	 * priv is the masked layout. The seed is split into Boolean shares before
	 * the reduction.
	 */
	mp_ret_t mp_crypto_sm2_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub);
	/**
	 * Default identity "1234567812345678". Writes 64 bytes and returns 64, or
	 * 0 and writes nothing. The nonce is drawn from the RNG. A missing RNG
	 * module or a failed draw fails the signature. With MP_CRYPTO_SCA the
	 * refreshed shares are written back on success. No mask entropy returns 0
	 * and leaves priv and sig as they were.
	 */
	unsigned int mp_crypto_sm2_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig);
	/**
	 * Same signature as mp_crypto_sm2_sign(). priv is not written. The new
	 * key bytes go to priv_out only after signing succeeds: a copy without
	 * MP_CRYPTO_SCA, the refreshed shares with it. Returns 0, writing neither
	 * output, on failure.
	 */
	unsigned int mp_crypto_sm2_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig);
	/**
	 * Sign with a user id. NULL id is the default "1234567812345678". A
	 * non-NULL id of length 0 is the empty identity (ENTL = 0). idlen above
	 * 8191 bytes is refused. Otherwise the same contract as mp_crypto_sm2_sign().
	 */
	unsigned int mp_crypto_sm2_sign_id(const void *priv, const void *id, unsigned int idlen, const void *msg, unsigned int len, uint8_t *sig);
	/**
	 * Same as mp_crypto_sm2_sign_id() with k supplied as a big-endian integer,
	 * reduced mod n. k of length 0, or longer than 64 bytes, or reducing to 0,
	 * is refused. Not on the generic dispatcher. There is no HMAC-SM3 nonce.
	 */
	unsigned int mp_crypto_sm2_sign_k(const void *priv, const void *id, unsigned int idlen, const void *msg, unsigned int len, const void *k, unsigned int klen, uint8_t *sig);
	/** Default identity. Raw x||y and r||s. */
	mp_bool_t mp_crypto_sm2_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen);
	/**
	 * NULL id is the default identity. A non-NULL id of length 0 is empty.
	 * r and s must sit in 1..n-1, r+s must not be 0 mod n, and the point
	 * check is mp_crypto_weierstrass_affine_ok.
	 */
	mp_bool_t mp_crypto_sm2_verify_id(const void *pub, const void *id, unsigned int idlen, const void *msg, unsigned int len, const void *sig, unsigned int siglen);

#endif
#endif
