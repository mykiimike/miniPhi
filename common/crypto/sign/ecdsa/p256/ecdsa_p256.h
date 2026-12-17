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
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P256

#ifndef _HAVE_MP_COMMON_ECDSA_P256_H
	#define _HAVE_MP_COMMON_ECDSA_P256_H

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
	 * @defgroup mpCommonEcdsaP256
	 * @{
	 */

	/** Workspaces. A caller waits when every one is held on another core. */
	#ifndef MP_CRYPTO_ECDSA_P256_SLOTS
		#define MP_CRYPTO_ECDSA_P256_SLOTS 1
	#endif

	#define MP_CRYPTO_ECDSA_P256_PUB 64
	#define MP_CRYPTO_ECDSA_P256_SIG 64
	#ifdef MP_CRYPTO_SCA
		/* d0, d1 (additive mod n), x0, x1 (Boolean shares of the 32-byte encoding), then the public key */
		#define MP_CRYPTO_ECDSA_P256_PRIV (32 + 32 + 32 + 32 + MP_CRYPTO_ECDSA_P256_PUB)
	#else
		#define MP_CRYPTO_ECDSA_P256_PRIV 32
	#endif

	/** @} */

	/**
	 * seedlen is at least 32. 32..39 bytes use the first 32, reduced mod n.
	 * 40 or more use the first min(seedlen, 64) bytes as a big-endian integer
	 * mod n, so the bias is at most 2^-64. FALSE when shorter or the result is 0.
	 * With MP_CRYPTO_SCA, priv is the masked layout. The seed is split into
	 * Boolean shares before the reduction, and this needs mask entropy.
	 */
	mp_ret_t mp_crypto_ecdsa_p256_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub);
	/**
	 * 32-byte scalar in, stored key out. Without MP_CRYPTO_SCA this copies.
	 * With it, the scalar is split into Boolean shares first. priv holds the
	 * shares and the public key. FALSE, and priv is not written, when the
	 * scalar is 0 or not below n (only that bit is opened), or no mask entropy.
	 */
	mp_ret_t mp_crypto_ecdsa_p256_priv_import(const void *raw32, void *priv);
	/**
	 * Stored key in, 32-byte scalar out. Without MP_CRYPTO_SCA this copies.
	 * With it, the additive shares are added mod n.
	 */
	mp_ret_t mp_crypto_ecdsa_p256_priv_export(const void *priv, void *raw32);
	/** With MP_CRYPTO_SCA this copies the public key stored in priv. */
	void mp_crypto_ecdsa_p256_public(const void *priv, void *pub);
	/**
	 * Writes 64 bytes and returns 64, or 0 when the key is not usable or
	 * MP_CRYPTO_ECDSA_VERIFY_SIGNED rejects the signature.
	 * The nonce is RFC 6979. Without MP_CRYPTO_ECDSA_DETERMINISTIC, 32 RNG
	 * bytes are the section 3.6 additional input when that draw succeeds.
	 * With MP_CRYPTO_SCA, priv is [in,out]: the scalar stays in shares, the
	 * refreshed shares are written back in one pass on success, and a caller
	 * that persists priv must persist a copy. k is two additive shares; the
	 * point is k0*G + k1*G and the inversion opens (k0+k1)*b, not k.
	 * No entropy returns 0, leaves sig unwritten and leaves priv as it was.
	 */
	unsigned int mp_crypto_ecdsa_p256_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig);
	/**
	 * Same result as mp_crypto_ecdsa_p256_sign(). priv is not written.
	 * With MP_CRYPTO_SCA the refreshed shares go to priv_out. Without it,
	 * priv is copied there and that copy is signed. Returns 0, writing
	 * nothing, when priv and priv_out overlap, or either overlaps sig.
	 */
	unsigned int mp_crypto_ecdsa_p256_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig);
	/**
	 * Role MP_CRYPTO_FUSE_ECDSA_P256. wrapped is the blob the series arch defines.
	 * Returns 64, or 0 when this series has no ECDSA P-256 accelerator.
	 */
	unsigned int mp_crypto_ecdsa_p256_sign_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig);
	#ifdef MP_ARCH_ECDSA_P256
		unsigned int mp_arch_ecdsa_p256_sign_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig);
	#endif
	mp_bool_t mp_crypto_ecdsa_p256_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen);

#endif
#endif
