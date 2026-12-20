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
#ifdef SUPPORT_COMMON_CRYPTO_KEM_MLKEM

#ifndef _HAVE_MP_COMMON_MLKEM_H
	#define _HAVE_MP_COMMON_MLKEM_H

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
	 * @defgroup mpCommonMlkem ML-KEM
	 * @{
	 */

	#ifndef MP_CRYPTO_MLKEM_LEVEL
		#error MP_CRYPTO_MLKEM_LEVEL is missing
	#endif
	#if MP_CRYPTO_MLKEM_LEVEL == 512
		#define MP_CRYPTO_MLKEM_K 2
		#define MP_CRYPTO_MLKEM_ETA1 3
		#define MP_CRYPTO_MLKEM_ETA2 2
		#define MP_CRYPTO_MLKEM_DU 10
		#define MP_CRYPTO_MLKEM_DV 4
	#elif MP_CRYPTO_MLKEM_LEVEL == 768
		#define MP_CRYPTO_MLKEM_K 3
		#define MP_CRYPTO_MLKEM_ETA1 2
		#define MP_CRYPTO_MLKEM_ETA2 2
		#define MP_CRYPTO_MLKEM_DU 10
		#define MP_CRYPTO_MLKEM_DV 4
	#elif MP_CRYPTO_MLKEM_LEVEL == 1024
		#define MP_CRYPTO_MLKEM_K 4
		#define MP_CRYPTO_MLKEM_ETA1 2
		#define MP_CRYPTO_MLKEM_ETA2 2
		#define MP_CRYPTO_MLKEM_DU 11
		#define MP_CRYPTO_MLKEM_DV 5
	#else
		#error MP_CRYPTO_MLKEM_LEVEL must be 512, 768 or 1024
	#endif

	/** Workspaces. A caller on another core waits when every one is held. */
	#ifndef MP_CRYPTO_MLKEM_SLOTS
		#define MP_CRYPTO_MLKEM_SLOTS 1
	#endif

	/* Off unless the build asks. Only the MP_CRYPTO_SCA encapsulation path reads it. */
	#ifndef MP_CRYPTO_SCA_ENCAPS
		#define MP_CRYPTO_SCA_ENCAPS 0
	#endif

	#define MP_CRYPTO_MLKEM_N 256
	#define MP_CRYPTO_MLKEM_SS 32
	#define MP_CRYPTO_MLKEM_SEED 64
	#define MP_CRYPTO_MLKEM_COINS 32
	/** 12-bit encoding of one polynomial */
	#define MP_CRYPTO_MLKEM_POLY12 384
	/** encapsulation key: t_hat || rho */
	#define MP_CRYPTO_MLKEM_PUB (MP_CRYPTO_MLKEM_K * MP_CRYPTO_MLKEM_POLY12 + 32)
	/**
	 * FIPS 203 decapsulation key: s_hat || ek || H(ek) || z.
	 * With MP_CRYPTO_SCA the stored key is longer: s_hat share 0 || ek || H(ek) || z share 0 || s_hat share 1 || z share 1.
	 * s_hat shares are 12-bit coefficients mod q, z shares are Boolean.
	 */
	#define MP_CRYPTO_MLKEM_DK (MP_CRYPTO_MLKEM_K * MP_CRYPTO_MLKEM_POLY12 + MP_CRYPTO_MLKEM_PUB + 64)
	#ifdef MP_CRYPTO_SCA
		#define MP_CRYPTO_MLKEM_PRIV (MP_CRYPTO_MLKEM_DK + MP_CRYPTO_MLKEM_K * MP_CRYPTO_MLKEM_POLY12 + 32)
	#else
		#define MP_CRYPTO_MLKEM_PRIV MP_CRYPTO_MLKEM_DK
	#endif
	#define MP_CRYPTO_MLKEM_CT ((MP_CRYPTO_MLKEM_K * MP_CRYPTO_MLKEM_DU * MP_CRYPTO_MLKEM_N / 8) + (MP_CRYPTO_MLKEM_DV * MP_CRYPTO_MLKEM_N / 8))

	/** @} */

	/*
	 * Every buffer has a size. An input (pub, priv, ct) must be exactly
	 * MP_CRYPTO_MLKEM_PUB, _PRIV or _CT bytes, an output at least that many;
	 * otherwise nothing is written and the call returns FALSE, 0 or NO.
	 */
	/**
	 * FIPS 203 key pair. seed is 64 fresh secret random bytes, d then z.
	 * This function does not draw them. With MP_CRYPTO_SCA, d and sigma stay Boolean shares through the masked Keccak, s is stored as arithmetic shares, and only t is opened into the public key. FALSE when seedlen is not 64 bytes, a pointer is missing, or, with MP_CRYPTO_SCA, no entropy is available. On FALSE, priv and pub are not written.
	 */
	mp_ret_t mp_crypto_mlkem_keypair(const void *seed, unsigned int seedlen, void *priv, unsigned int privsize, void *pub, unsigned int pubsize);
	/**
	 * Encapsulation. coins is 32 fresh secret random bytes, the message m.
	 * This function does not draw them. m is in the clear at this call. With MP_CRYPTO_SCA and MP_CRYPTO_SCA_ENCAPS, m is split into Boolean shares and encapsulation follows the masked re-encryption; K and the ciphertext are opened at the end. Returns the ciphertext length, or 0
	 * when coinslen is not 32, a pointer is missing, a 12-bit coefficient
	 * of the encapsulation key is not in 0..q-1, or that masked path has no entropy. On 0, ss and ct are not written.
	 */
	unsigned int mp_crypto_mlkem_encaps(const void *pub, unsigned int publen, const void *coins, unsigned int coinslen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize);
	/**
	 * Encapsulation that draws m. With MP_CRYPTO_SCA and MP_CRYPTO_SCA_ENCAPS, share 0 comes from mp_crypto_rng_bytes and share 1 from the mask generator; m is not formed. Otherwise m is drawn with mp_crypto_rng_bytes, passed to the ordinary encapsulation, and wiped. Returns the ciphertext length, or 0
	 * when a pointer is missing, a size is wrong, a 12-bit coefficient of the encapsulation key is not in 0..q-1, the draw fails, the RNG module is absent, or that masked path has no entropy. On 0, ss and ct are not written.
	 */
	unsigned int mp_crypto_mlkem_encaps_rng(const void *pub, unsigned int publen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize);
	/**
	 * Decapsulation. YES when ctlen is the ciphertext length and the stored
	 * H(ek) equals SHA3-256 of the embedded encapsulation key. ss is written
	 * then: the shared secret, or the implicit-rejection secret. NO otherwise,
	 * and ss is not written. With MP_CRYPTO_SCA the key holds two shares of
	 * s_hat and of z. NO is also returned, with ss and the key left untouched,
	 * when no entropy is available.
	 * @param[in,out] priv Refreshed shares are committed in one pass at the end of a successful decapsulation. A caller persisting the key must persist a copy, not this live buffer, if it needs power-loss safety. mp_crypto_mlkem_decaps_to writes that pass to a second buffer.
	 */
	mp_bool_t mp_crypto_mlkem_decaps(void *priv, unsigned int privlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
	/**
	 * Decapsulation into a second key buffer. priv_out and priv_in are the same pointer, or they do not overlap. The same pointer is mp_crypto_mlkem_decaps: one commit into that buffer. Two buffers are the A/B store: priv_in stays the previous key, priv_out receives the refreshed shares, and the caller swaps which buffer it keeps. A failed call writes neither ss nor priv_out. Without MP_CRYPTO_SCA a successful call copies priv_in to priv_out.
	 * @param[in] priv_in MP_CRYPTO_MLKEM_PRIV bytes
	 * @param[in] privlen Length of priv_in, exactly MP_CRYPTO_MLKEM_PRIV
	 * @param[out] priv_out Refreshed key, or a copy when MP_CRYPTO_SCA is off
	 * @param[in] privoutsize Bytes available at priv_out, at least MP_CRYPTO_MLKEM_PRIV
	 * @param[in] ct Ciphertext
	 * @param[in] ctlen Length of ct
	 * @param[out] ss 32-byte shared secret
	 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_MLKEM_SS
	 * @return YES on the same conditions as mp_crypto_mlkem_decaps. NO otherwise.
	 */
	mp_bool_t mp_crypto_mlkem_decaps_to(const void *priv_in, unsigned int privlen, void *priv_out, unsigned int privoutsize, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
	#ifdef MP_CRYPTO_SCA
	/**
	 * FIPS 203 decapsulation key to the masked layout. Shares are freshly drawn.
	 * @param[in] in MP_CRYPTO_MLKEM_DK bytes, s_hat || ek || H(ek) || z
	 * @param[in] inlen Length of in, exactly MP_CRYPTO_MLKEM_DK
	 * @param[out] out Masked key
	 * @param[in] outsize Bytes available at out, at least MP_CRYPTO_MLKEM_PRIV
	 * @return FALSE, and out is not written, when a size is wrong, a pointer is missing, a 12-bit coefficient of s_hat is not in 0..q-1, or no entropy is available
	 */
	mp_ret_t mp_crypto_mlkem_priv_import(const void *in, unsigned int inlen, void *out, unsigned int outsize);
	/**
	 * Masked decapsulation key to the FIPS 203 layout. The two shares of s_hat are added mod q and the two shares of z are xored: that recombination is the point of export.
	 * @param[in] in MP_CRYPTO_MLKEM_PRIV bytes
	 * @param[in] inlen Length of in, exactly MP_CRYPTO_MLKEM_PRIV
	 * @param[out] out Standard key
	 * @param[in] outsize Bytes available at out, at least MP_CRYPTO_MLKEM_DK
	 * @return FALSE, and out is not written, when a size is wrong, a pointer is missing, or no entropy is available
	 */
	mp_ret_t mp_crypto_mlkem_priv_export(const void *in, unsigned int inlen, void *out, unsigned int outsize);
	#endif
	/**
	 * Fuse path. A series accelerator provides mp_arch_mlkem_decaps_fuse().
	 * Prints once and returns NO when this series has none.
	 */
	mp_bool_t mp_crypto_mlkem_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
	#ifdef MP_ARCH_MLKEM
		mp_bool_t mp_arch_mlkem_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss);
	#endif

#endif
#endif
