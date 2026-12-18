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
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_EDDSA_ED448

#ifndef _HAVE_MP_COMMON_ED448_H
	#define _HAVE_MP_COMMON_ED448_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonEd448
	 * @{
	 */

	#define MP_CRYPTO_ED448_SEED 57
	#define MP_CRYPTO_ED448_PUB 57
	#define MP_CRYPTO_ED448_SIG 114
	/**
	 * Workspaces: operations on different cores at once. A caller never
	 * fails for lack of one, it waits.
	 */
	#ifndef MP_CRYPTO_ED448_SLOTS
		#define MP_CRYPTO_ED448_SLOTS 1
	#endif
	/**
	 * Without MP_CRYPTO_SCA the private key is the seed.
	 * With MP_CRYPTO_SCA it is a0 || a1 || prefix0 || prefix1 || A, 57 bytes
	 * each. a0 and a1 are additive shares of the pruned scalar mod L, the
	 * prefix is Boolean shares, and A is the public key. The seed is not stored.
	 */
	#ifdef MP_CRYPTO_SCA
		#define MP_CRYPTO_ED448_PRIV (57u * 5u)
	#else
		#define MP_CRYPTO_ED448_PRIV MP_CRYPTO_ED448_SEED
	#endif

	/** @} */

	/** seed is MP_CRYPTO_ED448_SEED bytes. FALSE when it is shorter or a pointer is missing. */
	mp_ret_t mp_crypto_ed448_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub);
	/**
	 * Seed to the stored private key. FALSE when a pointer is missing or,
	 * with MP_CRYPTO_SCA, the mask generator has no entropy: priv is then
	 * not written. The seed is not kept.
	 */
	mp_ret_t mp_crypto_ed448_priv_import(const void *seed57, void *priv);
	/** Writes the 57-byte public key. With MP_CRYPTO_SCA, A is copied out of priv. */
	void mp_crypto_ed448_public(const void *priv, void *pub);
	/**
	 * Empty context. Writes 114 bytes and returns 114, or 0.
	 * RFC 8032 deterministic unless MP_CRYPTO_SCA is set. With MP_CRYPTO_SCA
	 * the refreshed shares are written back only when the call succeeds.
	 * No entropy returns 0 and leaves priv untouched.
	 */
	unsigned int mp_crypto_ed448_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig);
	/**
	 * Same as mp_crypto_ed448_sign with an explicit context. ctxlen above 255
	 * returns 0 and writes nothing. A zero-length context is the generic path.
	 */
	unsigned int mp_crypto_ed448_sign_ctx(const void *priv, const void *msg, unsigned int len, const void *ctx, unsigned int ctxlen, uint8_t *sig);
	/**
	 * Reads priv, writes the refreshed key to priv_out, and does not write priv.
	 * Without MP_CRYPTO_SCA, copies the seed and signs. 0 when a pointer is
	 * missing, the buffers overlap, the context is too long, or entropy is missing.
	 */
	unsigned int mp_crypto_ed448_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig);
	/** YES when sig is an Ed448 signature by pub on msg, empty context. */
	mp_bool_t mp_crypto_ed448_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen);
	/**
	 * Same as mp_crypto_ed448_verify with an explicit context. A context longer
	 * than 255 bytes is rejected. The empty-context signature does not verify
	 * under a different context.
	 */
	mp_bool_t mp_crypto_ed448_verify_ctx(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen, const void *ctx, unsigned int ctxlen);

#endif
#endif
