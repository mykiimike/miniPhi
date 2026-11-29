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
#ifdef SUPPORT_COMMON_CRYPTO_KEM_X25519

#ifndef _HAVE_MP_COMMON_X25519_H
	#define _HAVE_MP_COMMON_X25519_H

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
	 * @defgroup mpCommonX25519 X25519 KEM
	 * @{
	 */

	#define MP_CRYPTO_X25519_PRIV 32
	#define MP_CRYPTO_X25519_PUB 32
	#define MP_CRYPTO_X25519_CT 32
	#define MP_CRYPTO_X25519_SS 32
	#define MP_CRYPTO_X25519_SEED 32
	#define MP_CRYPTO_X25519_COINS 32

	/** @} */

	/**
	 * RFC 7748. scalar is clamped inside. point is a u-coordinate.
	 * out and the inputs are 32 bytes, little-endian.
	 */
	void mp_crypto_x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]);
	/*
	 * Every buffer has a size. An input (pub, priv, ct) must be exactly
	 * MP_CRYPTO_X25519_PUB, _PRIV or _CT bytes, an output at least that many;
	 * otherwise nothing is written and the call returns FALSE, 0 or NO.
	 */
	/** FALSE when the seed is shorter than 32 bytes. The seed is the private key. */
	mp_ret_t mp_crypto_x25519_keypair(const void *seed, unsigned int seedlen, void *priv, unsigned int privsize, void *pub, unsigned int pubsize);
	/**
	 * DHKEM(X25519, HKDF-SHA256). coins is the 32-byte ephemeral secret.
	 * Returns 32, or 0.
	 */
	unsigned int mp_crypto_x25519_encaps(const void *pub, unsigned int publen, const void *coins, unsigned int coinslen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize);
	/** YES when ctlen is 32. ss is the DHKEM shared secret. */
	mp_bool_t mp_crypto_x25519_decaps(void *priv, unsigned int privlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
	/** Prints once and returns NO when this series has no X25519 accelerator. */
	mp_bool_t mp_crypto_x25519_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
	#ifdef MP_ARCH_X25519
		mp_bool_t mp_arch_x25519_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss);
	#endif

#endif
#endif
