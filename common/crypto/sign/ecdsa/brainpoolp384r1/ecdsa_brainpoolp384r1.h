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
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP384R1

#ifndef _HAVE_MP_COMMON_ECDSA_BRAINPOOLP384R1_H
	#define _HAVE_MP_COMMON_ECDSA_BRAINPOOLP384R1_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonEcdsaBrainpoolP384r1
	 * @{
	 */

	/** Workspaces. A caller waits when every one is held on another core. */
	#ifndef MP_CRYPTO_ECDSA_BRAINPOOLP384R1_SLOTS
		#define MP_CRYPTO_ECDSA_BRAINPOOLP384R1_SLOTS 1
	#endif

	#define MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PUB 96
	#define MP_CRYPTO_ECDSA_BRAINPOOLP384R1_SIG 96
	#ifdef MP_CRYPTO_SCA
		/* d0, d1 (additive mod n), x0, x1 (Boolean shares of the 48-byte encoding), then the public key */
		#define MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PRIV (48 + 48 + 48 + 48 + MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PUB)
	#else
		#define MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PRIV 48
	#endif

	/** @} */

	/**
	 * seedlen is at least 48. 48..55 bytes use the first 48, reduced mod n.
	 * 56 or more use the first min(seedlen, 96) bytes as a big-endian integer
	 * mod n. FALSE when shorter, when the result is 0, or when mask entropy
	 * is missing. With MP_CRYPTO_SCA, priv is the masked layout. The seed is
	 * split into Boolean shares before the reduction. Overlapping priv and
	 * pub are refused without writing either output.
	 */
	mp_ret_t mp_crypto_ecdsa_brainpoolp384r1_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub);
	mp_ret_t mp_crypto_ecdsa_brainpoolp384r1_priv_import(const void *raw48, void *priv);
	mp_ret_t mp_crypto_ecdsa_brainpoolp384r1_priv_export(const void *priv, void *raw48);
	mp_ret_t mp_crypto_ecdsa_brainpoolp384r1_public(const void *priv, void *pub);
	unsigned int mp_crypto_ecdsa_brainpoolp384r1_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig);
	unsigned int mp_crypto_ecdsa_brainpoolp384r1_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig);
	mp_bool_t mp_crypto_ecdsa_brainpoolp384r1_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen);

#endif
#endif
