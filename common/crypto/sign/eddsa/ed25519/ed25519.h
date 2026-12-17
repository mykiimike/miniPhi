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
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ED25519

#ifndef _HAVE_MP_COMMON_ED25519_H
	#define _HAVE_MP_COMMON_ED25519_H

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
	 * @defgroup mpCommonEd25519
	 * @{
	 */

	#define MP_CRYPTO_ED25519_SEED 32
	#define MP_CRYPTO_ED25519_PUB 32
	#define MP_CRYPTO_ED25519_SIG 64
	/**
	 * Workspaces: operations on different cores at once. A caller never
	 * fails for lack of one, it waits.
	 */
	#ifndef MP_CRYPTO_ED25519_SLOTS
		#define MP_CRYPTO_ED25519_SLOTS 1
	#endif
	/**
	 * Without MP_CRYPTO_SCA the private key is the seed.
	 * With MP_CRYPTO_SCA it is a0 || a1 || prefix0 || prefix1 || A, 32 bytes
	 * each. a0 and a1 are additive shares of the clamped scalar mod L, the
	 * prefix is Boolean shares, and A is the public key. The seed is not
	 * stored: there is no export, and a caller that still needs the seed
	 * keeps its own copy.
	 */
	#ifdef MP_CRYPTO_SCA
		#define MP_CRYPTO_ED25519_PRIV (32u * 5u)
	#else
		#define MP_CRYPTO_ED25519_PRIV MP_CRYPTO_ED25519_SEED
	#endif

	/** @} */

	/** seed is MP_CRYPTO_ED25519_SEED bytes; FALSE when it is shorter. priv is MP_CRYPTO_ED25519_PRIV bytes */
	mp_ret_t mp_crypto_ed25519_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub);
	/**
	 * Seed to the stored private key. seed32 is MP_CRYPTO_ED25519_SEED bytes,
	 * priv is MP_CRYPTO_ED25519_PRIV. FALSE when a pointer is missing or,
	 * with MP_CRYPTO_SCA, the mask generator has no entropy: priv is then
	 * not written. With MP_CRYPTO_SCA the seed is hashed once on Boolean
	 * shares. The clamp runs on those shares. b2a_wide turns the clamped
	 * scalar into integer shares; each is reduced mod L and the public
	 * offset is subtracted from one, so a is not recombined. A = a0*B + a1*B.
	 * The prefix stays shared. A is stored in the clear. The seed is not kept.
	 */
	mp_ret_t mp_crypto_ed25519_priv_import(const void *seed32, void *priv);
	/** writes the 32-byte public key. With MP_CRYPTO_SCA, A is copied out of priv */
	void mp_crypto_ed25519_public(const void *priv, void *pub);
	/**
	 * Writes 64 bytes and returns 64, or 0 when priv is missing or
	 * MP_CRYPTO_ED25519_VERIFY_SIGNED rejects the signature.
	 * The signature is RFC 8032 and deterministic, unless MP_CRYPTO_SCA is set.
	 * priv is then [in,out] despite the const (the generic table types it
	 * that way): the shares are refreshed in scratch (a0 += r, a1 -= r mod
	 * L, prefix0 ^= m, prefix1 ^= m) and written back in one pass only when
	 * the call succeeds. A caller that persists priv must persist a copy,
	 * not this live buffer. No entropy returns 0, writes no signature and
	 * leaves priv untouched. The nonce mixes a fresh 32-byte Z ahead of the
	 * prefix shares. a and the nonce digest stay in shares. s = r0 + r1 +
	 * k*a0 + k*a1, and only s is opened. Those signatures are not
	 * deterministic; they still verify.
	 */
	unsigned int mp_crypto_ed25519_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig);
	/**
	 * Same return as mp_crypto_ed25519_sign. Reads priv, writes the refreshed
	 * shares to priv_out, and does not write priv. Without MP_CRYPTO_SCA,
	 * copies priv to priv_out and signs. 0, with nothing written, when a
	 * pointer is missing, the buffers overlap, entropy is missing, or the
	 * fault check rejects the signature.
	 */
	unsigned int mp_crypto_ed25519_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig);
	/**
	 * Role MP_CRYPTO_FUSE_ED25519. wrapped is the blob the series arch defines.
	 * Returns the signature size, or 0 when this series has no Ed25519 accelerator.
	 */
	unsigned int mp_crypto_ed25519_sign_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig);
	#ifdef MP_ARCH_ED25519
		unsigned int mp_arch_ed25519_sign_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig);
	#endif
	/** YES when sig is a signature by pub on msg */
	mp_bool_t mp_crypto_ed25519_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen);

#endif
#endif
