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
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_LMS

#ifndef _HAVE_MP_COMMON_LMS_H
	#define _HAVE_MP_COMMON_LMS_H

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
	 * @defgroup mpCommonLms
	 * @{
	 */

	/* LMS_SHA256_M32_H5 with LMOTS_SHA256_N32_W8 (RFC 8554) */
	#define MP_CRYPTO_LMS_N 32
	#define MP_CRYPTO_LMS_W 8
	#define MP_CRYPTO_LMS_P 34
	#define MP_CRYPTO_LMS_LS 0
	#define MP_CRYPTO_LMS_H 5
	#define MP_CRYPTO_LMS_M 32
	#define MP_CRYPTO_LMS_LEAVES 32

	/* u32str(type=5) || u32str(otstype=4) || I(16) || T[1](32) */
	#define MP_CRYPTO_LMS_PUB 56
	/* Persistent secret: I(16) || seed(32) || q(4).
	 * mp_crypto_lms_priv_t is larger. Allocate the struct.
	 * persist stores these 52 bytes, not the function pointers. */
	#define MP_CRYPTO_LMS_PRIV 52
	/* q(4) || lmots_sig(1124) || type(4) || path(5*32) */
	#define MP_CRYPTO_LMS_SIG 1292

	#define MP_CRYPTO_LMS_TYPE 5
	#define MP_CRYPTO_LMS_OTS_TYPE 4

	/* Secret LM-OTS chain hashes. 0 leaves them on plain SHA-256.
	 * 1 matters only together with MP_CRYPTO_SCA. A build that does not
	 * define it stays at 0. */
	#ifndef MP_CRYPTO_SCA_HASHSIG
		#define MP_CRYPTO_SCA_HASHSIG 0
	#endif

	/* Workspaces: operations on different cores at once. A caller waits. */
	#ifndef MP_CRYPTO_LMS_SLOTS
		#define MP_CRYPTO_LMS_SLOTS 1
	#endif

	/**
	 * Stateful private key (RFC 8554 §5.4.1, NIST SP 800-208 §8.1).
	 * q is the next unused leaf. A leaf is used at most once, ever.
	 * sign reserves it under a pool of one slot: the in-memory q becomes
	 * q+1 and that leaf is never handed out again in this boot, even when
	 * two signatures of this key run at once. That pool is then released.
	 * persist is called with a snapshot of I, the seed and that reserved q
	 * (not a pointer to the caller's key; do not retain it). persist must
	 * make a q of at least that value durable, must not move a stored q
	 * backwards, and must return TRUE only after the write has landed.
	 * The function pointers are not key material.
	 * load, when not NULL, runs next, still outside both pools. It copies
	 * the durable key into the struct it is given. sign writes a signature
	 * only when that q is >= the reserved value. When it is below the
	 * highest q reserved so far, a concurrent signer of this key wrote an
	 * older q after ours: sign calls persist again with that highest q,
	 * up to four calls in all, then fails. NULL load skips the read-back,
	 * so a persist that returns TRUE without storing, or that loses that
	 * race, can reuse a leaf after reboot.
	 * NULL persist, FALSE from either callback, or a short read-back fails
	 * the signature, wipes the signature buffer, and leaves the reserved
	 * leaf burned. Rolling q back can reuse it if the write landed. A
	 * power loss after persist returns and before the signature is
	 * published wastes that leaf. q >= 2^h stays exhausted.
	 * persist and load do not run under the reservation pool or a
	 * workspace, so a flash write does not hold the kernel ceiling. They
	 * must not call sign on this key.
	 * The signature takes one workspace (MP_CRYPTO_LMS_SLOTS). A caller
	 * waits when every workspace is held. Two keys, and two signatures of
	 * one key after distinct leaves were reserved, use different
	 * workspaces at once. The one-time counter is the single-slot
	 * reservation, not the workspace: every key's q is reserved there,
	 * so two reservations cannot overlap.
	 */
	typedef struct mp_crypto_lms_priv_s mp_crypto_lms_priv_t;
	struct mp_crypto_lms_priv_s {
		uint8_t I[16];
		uint8_t seed[32];
		/** next unused leaf; sign reserves q+1 before persist, and does not move it backwards */
		uint32_t q;
		/** durable write of the reserved key; NULL rejects every signature */
		mp_ret_t (*persist)(const mp_crypto_lms_priv_t *priv, void *user);
		/** optional read-back; NULL trusts persist. Fills *stored from durable storage. */
		mp_ret_t (*load)(mp_crypto_lms_priv_t *stored, void *user);
		void *user;
	};

	/**
	 * FALSE when the seed is shorter than 32 bytes. A seed of 48 bytes or
	 * more stores seed[0..31] as SEED and seed[32..47] as I. A seed of
	 * 32..47 bytes stores seed[0..31] as SEED and sets I to the first 16
	 * bytes of SHA-256(SEED || u16str(0xffff) || u8(0xff)). The stored key
	 * stays I || SEED || q (52 bytes). Sets q to 0 and clears persist,
	 * load and user. With MP_CRYPTO_SCA, also FALSE when the mask
	 * generator has no entropy: priv and pub are then left untouched, and
	 * the 32-byte I derivation runs on the masked SHA-256. SEED does not
	 * enter plain SHA-256 on that path. MP_CRYPTO_SCA_HASHSIG runs each
	 * LM-OTS chain on masked SHA-256 and opens the chain end before the
	 * public-key hash.
	 */
	mp_ret_t mp_crypto_lms_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub);
	/**
	 * MP_CRYPTO_LMS_SIG, or 0. priv is mutable. 0 when the key is exhausted,
	 * persist is NULL, persist or load returns FALSE, or the read-back q is
	 * below the reserved value. With MP_CRYPTO_SCA, also 0 when the mask
	 * generator has no entropy: that happens before q advances and before
	 * persist. MP_CRYPTO_SCA_HASHSIG keeps each LM-OTS chain masked until
	 * the signature element, and the full chains of the other leaves masked
	 * until their public chain end. If entropy is gone only after the leaf
	 * was reserved, the signature still fails and that leaf stays burned.
	 * On 0, sig is wiped
	 * and q is not moved backwards.
	 */
	unsigned int mp_crypto_lms_sign(mp_crypto_lms_priv_t *priv, const void *msg, unsigned int len, uint8_t *sig);
	/** unused leaves, or 0 when priv is NULL or q >= 2^h */
	uint32_t mp_crypto_lms_remaining(const mp_crypto_lms_priv_t *priv);
	/**
	 * Role MP_CRYPTO_FUSE_LMS. wrapped is the blob the series arch defines.
	 * Returns the signature size, or 0 when this series has no LMS accelerator.
	 */
	unsigned int mp_crypto_lms_sign_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig);
	#ifdef MP_ARCH_LMS
		unsigned int mp_arch_lms_sign_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig);
	#endif
	/** YES when the signature checks. NO when q >= 2^h, a typecode is wrong, or the length is not MP_CRYPTO_LMS_SIG. */
	mp_bool_t mp_crypto_lms_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen);

	/** @} */

#endif
#endif
