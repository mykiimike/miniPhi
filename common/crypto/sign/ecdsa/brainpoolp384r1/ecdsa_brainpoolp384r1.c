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

#include <mp.h>

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP384R1

#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/lock.h>
#include <crypto/sha384.h>
#include "../../../ecc/weierstrass/weierstrass.h"
#ifdef MP_CRYPTO_SCA
	#include <crypto/mask.h>
#endif
#if !defined(MP_CRYPTO_ECDSA_BRAINPOOLP384R1_DETERMINISTIC) && !defined(MP_CRYPTO_ECDSA_DETERMINISTIC)
	#ifdef SUPPORT_COMMON_CRYPTO_RNG
		#include <crypto/rng.h>
	#endif
#endif
#ifndef MP_CRYPTO_SCA
	#include <crypto/hmac.h>
#endif

/**
@defgroup mpCommonEcdsaBrainpoolP384r1 ECDSA brainpoolP384r1

@ingroup mpCommon

@brief ECDSA on RFC 5639 brainpoolP384r1, SHA-384, RFC 6979

Points and the public-key check come from the Weierstrass module. The
ordinary private key is 48 bytes. Signing is HMAC-SHA-384 RFC 6979.
The shared Brainpool body is ecdsa_brainpool.c.

@{
*/

#if defined(MP_CRYPTO_ECDSA_BRAINPOOLP384R1_DETERMINISTIC) || defined(MP_CRYPTO_ECDSA_DETERMINISTIC)
#define BP_DETERMINISTIC 1
#endif
#if defined(MP_CRYPTO_ECDSA_BRAINPOOLP384R1_VERIFY_SIGNED) || defined(MP_CRYPTO_ECDSA_VERIFY_SIGNED)
#define BP_VERIFY_SIGNED
#endif
#ifdef MP_CRYPTO_ECDSA_BRAINPOOLP384R1_ACCOUNT
#define BP_ACCOUNT
#endif

#define L 12
#define B 48
#define BP_SLOTS MP_CRYPTO_ECDSA_BRAINPOOLP384R1_SLOTS
#define BP_PRIV MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PRIV
#define BP_PUB MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PUB
#define BP_SIG MP_CRYPTO_ECDSA_BRAINPOOLP384R1_SIG
#define BP_HMAC "SHA384"
#define BP_HASH mp_crypto_sha384
#define BP_KEYPAIR mp_crypto_ecdsa_brainpoolp384r1_keypair
#define BP_IMPORT mp_crypto_ecdsa_brainpoolp384r1_priv_import
#define BP_EXPORT mp_crypto_ecdsa_brainpoolp384r1_priv_export
#define BP_PUBLIC mp_crypto_ecdsa_brainpoolp384r1_public
#define BP_SIGN mp_crypto_ecdsa_brainpoolp384r1_sign
#define BP_SIGN_TO mp_crypto_ecdsa_brainpoolp384r1_sign_to
#define BP_VERIFY mp_crypto_ecdsa_brainpoolp384r1_verify

static const mp_crypto_weierstrass_curve_t *curve(void) {
	return(mp_crypto_weierstrass_brainpoolp384r1());
}

#include "../brainpoolp256r1/ecdsa_brainpool.c"

/**@}*/

#endif
