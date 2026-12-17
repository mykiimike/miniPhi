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
#ifdef SUPPORT_COMMON_CRYPTO_KEM_P256

#ifndef _HAVE_MP_COMMON_P256_H
	#define _HAVE_MP_COMMON_P256_H

	#include <stdint.h>
	#include <crypto/weierstrass.h>
	#ifdef SUPPORT_COMMON_CRYPTO_FUSE
		#include <crypto/fuse.h>
	#else
		#ifndef _HAVE_MP_FUSE_T
			#define _HAVE_MP_FUSE_T
			typedef struct mp_crypto_fuse_s mp_crypto_fuse_t;
		#endif
	#endif

	/**
	 * @defgroup mpCommonP256 P-256 KEM
	 * @{
	 */

	#define MP_CRYPTO_P256_PRIV 32
	#define MP_CRYPTO_P256_PUB 65
	#define MP_CRYPTO_P256_CT 65
	#define MP_CRYPTO_P256_SS 32
	#define MP_CRYPTO_P256_SEED 32
	#define MP_CRYPTO_P256_COINS 32

	/** @} */

	/*
	 * Every buffer has a size. An input (pub, priv, ct) must be exactly
	 * MP_CRYPTO_P256_PUB, _PRIV or _CT bytes, an output at least that many;
	 * otherwise nothing is written and the call returns FALSE, 0 or NO.
	 *
	 * RFC 9180 section 7.1.3, NIST curves:
	 *
	 *   def DeriveKeyPair(ikm):
	 *     dkp_prk = LabeledExtract("", "dkp_prk", ikm)
	 *     sk = 0
	 *     counter = 0
	 *     while sk == 0 or sk >= order:
	 *       if counter > 255:
	 *         raise DeriveKeyPairError
	 *       bytes = LabeledExpand(dkp_prk, "candidate",
	 *                             I2OSP(counter, 1), Nsk)
	 *       bytes[0] = bytes[0] & bitmask
	 *       sk = OS2IP(bytes)
	 *       counter = counter + 1
	 *     return (sk, pk(sk))
	 *
	 * bitmask is 0xFF for P-256. The seed is that ikm, at least 32 bytes.
	 * The stored private key is the 32-byte scalar sk.
	 *
	 * Encapsulation coins are the 32-byte ephemeral IKM. Encaps runs
	 * DeriveKeyPair on those coins, the same way RFC 9180 Encaps calls
	 * GenerateKeyPair, which is DeriveKeyPair(random(Nsk)). On X25519 the
	 * X25519 module documents coins as the ephemeral secret because that
	 * module treats the seed as the private key. On P-256 the RFC 9180
	 * appendix A.3 known-answer test uses ikmE as the encaps randomness
	 * and skEm as the derived scalar, so coins are ikmE.
	 */
	/** FALSE when the seed is shorter than 32 bytes. The seed is DeriveKeyPair ikm. */
	mp_ret_t mp_crypto_p256_keypair(const void *seed, unsigned int seedlen, void *priv, unsigned int privsize, void *pub, unsigned int pubsize);
	/**
	 * DHKEM(P-256, HKDF-SHA256). coins is the 32-byte ephemeral IKM.
	 * Returns 65, or 0.
	 */
	unsigned int mp_crypto_p256_encaps(const void *pub, unsigned int publen, const void *coins, unsigned int coinslen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize);
	/** YES when ctlen is 65 and the point, the scalar and the DH output are valid. ss is the DHKEM shared secret. */
	mp_bool_t mp_crypto_p256_decaps(void *priv, unsigned int privlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
	/** Prints once and returns NO: this build has no P-256 fuse path. */
	mp_bool_t mp_crypto_p256_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);

#endif
#endif
