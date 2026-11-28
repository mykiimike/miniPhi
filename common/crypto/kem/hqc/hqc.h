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
#ifdef SUPPORT_COMMON_CRYPTO_KEM_HQC

#ifndef _HAVE_MP_COMMON_HQC_H
	#define _HAVE_MP_COMMON_HQC_H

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
	 * @defgroup mpCommonHqc HQC-128
	 * @{
	 */

	#define MP_CRYPTO_HQC_N 17669
	#define MP_CRYPTO_HQC_SEED_BYTES 40
	#define MP_CRYPTO_HQC_SALT 16
	#define MP_CRYPTO_HQC_MSG 16
	/** pk_seed || s */
	#define MP_CRYPTO_HQC_PUB 2249
	/** standard private key: sk_seed || sigma || pk */
	#define MP_CRYPTO_HQC_PRIV_PLAIN (MP_CRYPTO_HQC_SEED_BYTES + MP_CRYPTO_HQC_MSG + MP_CRYPTO_HQC_PUB)
	/**
	 * With MP_CRYPTO_SCA the private key holds two shares of the secret
	 * seed, two shares of sigma, then the public key. Import and export
	 * convert to and from MP_CRYPTO_HQC_PRIV_PLAIN.
	 */
#ifdef MP_CRYPTO_SCA
	#define MP_CRYPTO_HQC_PRIV (2 * MP_CRYPTO_HQC_SEED_BYTES + 2 * MP_CRYPTO_HQC_MSG + MP_CRYPTO_HQC_PUB)
#else
	#define MP_CRYPTO_HQC_PRIV MP_CRYPTO_HQC_PRIV_PLAIN
#endif
	/** u || v || salt */
	#define MP_CRYPTO_HQC_CT 4433
	#define MP_CRYPTO_HQC_SS 64
	/** sk_seed || sigma || pk_seed */
	#define MP_CRYPTO_HQC_SEED 96
	/** message || salt */
	#define MP_CRYPTO_HQC_COINS 32
	/**
	 * Masked encapsulation. 0 leaves mp_crypto_hqc_encaps on the unmasked
	 * path. It has an effect only together with MP_CRYPTO_SCA.
	 */
	#ifndef MP_CRYPTO_SCA_ENCAPS
		#define MP_CRYPTO_SCA_ENCAPS 0
	#endif

	/** @} */

	/*
	 * Every buffer has a size. An input (pub, priv, ct) must be exactly
	 * MP_CRYPTO_HQC_PUB, _PRIV or _CT bytes, an output at least that many;
	 * otherwise nothing is written and the call returns FALSE, 0 or NO.
	 */
	/**
	 * Key pair from seed: 40 bytes of secret seed, 16 of sigma, 40 of public seed.
	 * FALSE when the seed is shorter. With MP_CRYPTO_SCA the secret seed is
	 * split before the expander, x and y are sampled from the masked SHAKE,
	 * and s = x + h*y is computed on shares (h is the public vector). s is
	 * opened into the public key. priv holds shares of the seed and of sigma,
	 * which this call does not recombine, then the public key. FALSE, and
	 * nothing is written, when the mask generator has no entropy.
	 */
	mp_ret_t mp_crypto_hqc_keypair(const void *seed, unsigned int seedlen, void *priv, unsigned int privsize, void *pub, unsigned int pubsize);
	/**
	 * Encapsulation. coins is 16 bytes of message then 16 of salt.
	 * Returns the ciphertext length, or 0. With MP_CRYPTO_SCA and
	 * MP_CRYPTO_SCA_ENCAPS the message is split, u and v are built on
	 * shares by the decapsulation re-encryption, the ciphertext is opened
	 * and the shared secret is opened after it. 0, and nothing is written,
	 * when the mask generator has no entropy. MP_CRYPTO_SCA_ENCAPS without
	 * MP_CRYPTO_SCA leaves this unmasked.
	 */
	unsigned int mp_crypto_hqc_encaps(const void *pub, unsigned int publen, const void *coins, unsigned int coinslen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize);
	/**
	 * Encapsulation that draws its own coins. Returns the ciphertext length,
	 * or 0. With MP_CRYPTO_SCA and MP_CRYPTO_SCA_ENCAPS the message is two
	 * shares, one from mp_crypto_rng_bytes and one from the mask generator,
	 * and those shares are not combined. The salt is public: it is drawn
	 * from mp_crypto_rng_bytes and stored in the ciphertext, not from the
	 * mask generator. Otherwise the 32 coins are drawn, passed to
	 * mp_crypto_hqc_encaps and wiped. 0, and nothing is written, when a
	 * draw fails or a length is wrong.
	 */
	unsigned int mp_crypto_hqc_encaps_rng(const void *pub, unsigned int publen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize);
	/**
	 * YES when ctlen is the ciphertext length. A rejected ciphertext still
	 * writes a shared secret, derived from sigma instead of the message.
	 * With MP_CRYPTO_SCA, priv is [in,out]: the masked layout. Refreshed
	 * shares are committed in one copy at the end of a successful call.
	 * A caller that persists the key must persist a copy, not this live
	 * buffer, so a power loss cannot tear the shares. mp_crypto_hqc_decaps_to
	 * writes that copy itself. NO, and ss is left untouched, when the mask
	 * generator has no entropy; the key is then left unchanged.
	 */
	mp_bool_t mp_crypto_hqc_decaps(void *priv, unsigned int privlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
	/**
	 * Decapsulate and write the refreshed private key to priv_out.
	 * priv is only read. With MP_CRYPTO_SCA the new shares and the public
	 * key are copied into priv_out, and the call returns only after that
	 * copy. A caller with two persistent slots (A and B) writes the idle
	 * slot and starts using it only once this returns YES: a power loss
	 * during the call leaves the previous slot intact. The same buffer
	 * as priv is the in-place refresh. Without MP_CRYPTO_SCA, priv_out
	 * receives a copy of priv. NO, and neither ss nor priv_out is written,
	 * when a length is wrong or the mask generator has no entropy.
	 */
	mp_bool_t mp_crypto_hqc_decaps_to(void *priv, unsigned int privlen, void *priv_out, unsigned int privoutsize, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
#ifdef MP_CRYPTO_SCA
	/**
	 * Standard private key (MP_CRYPTO_HQC_PRIV_PLAIN bytes: seed, sigma,
	 * public key) into the masked layout. FALSE, and priv untouched, when
	 * a length is wrong or the mask generator has no entropy.
	 */
	mp_ret_t mp_crypto_hqc_priv_import(void *priv, unsigned int privsize, const void *plain, unsigned int plainlen);
	/**
	 * Masked private key back to the standard encoding. The shares are
	 * combined because the caller asked for that encoding; decapsulation
	 * does not do this. FALSE when a length is wrong.
	 */
	mp_ret_t mp_crypto_hqc_priv_export(const void *priv, unsigned int privlen, void *plain, unsigned int plainsize);
#endif
	/** Prints once and returns NO when this series has no HQC accelerator. */
	mp_bool_t mp_crypto_hqc_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
	#ifdef MP_ARCH_HQC
		mp_bool_t mp_arch_hqc_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss);
	#endif

#endif
#endif
