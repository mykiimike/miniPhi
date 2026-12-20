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
#ifdef SUPPORT_COMMON_CRYPTO_KEM_RSAKEM

#ifndef _HAVE_MP_COMMON_RSAKEM_H
	#define _HAVE_MP_COMMON_RSAKEM_H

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
	 * @defgroup mpCommonRsakem RSA-KEM
	 * @{
	 */

	/** Workspaces so operations on different cores run at once. A caller never fails for lack of one; it waits. */
	#ifndef MP_CRYPTO_RSA_KEM_SLOTS
		#define MP_CRYPTO_RSA_KEM_SLOTS 1
	#endif

	#ifndef MP_CRYPTO_RSAKEM_KDF2
		/* 0: shared secret is 32 bytes of SHAKE-256(z).
		 * 1: ISO/IEC 18033-2 and RFC 5990 KDF2 with SHA-256,
		 * Hash(Z || I2OSP(i, 4)) for i starting at 1. The secret is one hash
		 * long, so that is SHA-256(Z || 00 00 00 01). */
		#define MP_CRYPTO_RSAKEM_KDF2 0
	#endif

	#define MP_CRYPTO_RSAKEM_PUB MP_CRYPTO_RSA_PUB
	#define MP_CRYPTO_RSAKEM_PRIV MP_CRYPTO_RSA_PRIV
	#define MP_CRYPTO_RSAKEM_CT MP_CRYPTO_RSA_MODULUS
	#define MP_CRYPTO_RSAKEM_SS 32
	#define MP_CRYPTO_RSAKEM_SEED 32
	/** one modulus, the integer z */
	#define MP_CRYPTO_RSAKEM_COINS MP_CRYPTO_RSA_MODULUS

	/** @} */

	/*
	 * Every buffer has a size. An input (pub, priv, ct) must be exactly
	 * MP_CRYPTO_RSAKEM_PUB, _PRIV or _CT bytes, an output at least that many;
	 * otherwise nothing is written and the call returns FALSE, 0 or NO.
	 */
	/**
	 * The RSA key pair. seed is at least 32 bytes. Far too slow for the screen.
	 */
	mp_ret_t mp_crypto_rsakem_keypair(const void *seed, unsigned int seedlen, void *priv, unsigned int privsize, void *pub, unsigned int pubsize);
	/**
	 * coins is z, one modulus of big-endian bytes, in the range [1, n).
	 * The shared secret is 32 bytes. By default that is SHAKE-256 over those
	 * bytes. RFC 5990 and ISO/IEC 18033-2 specify KDF2 or KDF3 with SHA-2;
	 * MP_CRYPTO_RSAKEM_KDF2 (default 0) selects KDF2 with SHA-256,
	 * Hash(Z || I2OSP(i, 4)) from i = 1. Returns the ciphertext length, or 0
	 * when z is out of range.
	 */
	unsigned int mp_crypto_rsakem_encaps(const void *pub, unsigned int publen, const void *coins, unsigned int coinslen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize);
	/**
	 * YES when ctlen is one modulus. A ciphertext outside [1, n), or one whose
	 * CRT result fails the z^e check, still writes a 32-byte rejection secret
	 * (SHAKE-256 of the ciphertext, either KDF). The CRT exponents are always
	 * blinded. NO when that draw fails, or when base blinding is on and its
	 * draw fails; ss is then untouched. MP_CRYPTO_SCA always blinds the base
	 * as well, reads priv only, and draws r and the exponent masks from one
	 * mask generator. No entropy returns NO with ss untouched. The private
	 * key layout does not change.
	 */
	mp_bool_t mp_crypto_rsakem_decaps(void *priv, unsigned int privlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
	/** Prints once and returns NO when this series has no RSA-KEM accelerator. */
	mp_bool_t mp_crypto_rsakem_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
	#ifdef MP_ARCH_RSAKEM
		mp_bool_t mp_arch_rsakem_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss);
	#endif

#endif
#endif
