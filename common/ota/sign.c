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

#include "need.h"
#include <mp.h>

#ifdef SUPPORT_COMMON_OTA

#include "port.h"

#if MP_OTA_SIGN == MP_OTA_SIGN_ED25519
	#include <crypto/ed25519.h>
#elif MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P256
	#include <crypto/ecdsa_p256.h>
#elif MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P384
	#include <crypto/ecdsa_p384.h>
#elif MP_OTA_SIGN == MP_OTA_SIGN_LMS
	#include <crypto/lms.h>
#elif MP_OTA_SIGN == MP_OTA_SIGN_MLDSA
	#include <crypto/mldsa.h>
#elif MP_OTA_SIGN == MP_OTA_SIGN_SLHDSA
	#include <crypto/slh.h>
#endif

#if MP_OTA_SIGN_PQ == MP_OTA_SIGN_MLDSA
	#include <crypto/mldsa.h>
#elif MP_OTA_SIGN_PQ == MP_OTA_SIGN_SLHDSA
	#include <crypto/slh.h>
#endif

static mp_ret_t full(unsigned int n, unsigned int expect, uint8_t *sig) {
	if(n == expect)
		return(TRUE);
	if(sig && expect)
		mp_crypto_wipe(sig, expect);
	return(FALSE);
}

mp_ret_t mp_ota_sign_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub) {
	if(!seed || !priv || !pub || seedlen < MP_OTA_SIGN_SEED)
		return(FALSE);
#if MP_OTA_SIGN == MP_OTA_SIGN_ED25519
	return(mp_crypto_ed25519_keypair(seed, seedlen, priv, pub));
#elif MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P256
	return(mp_crypto_ecdsa_p256_keypair(seed, seedlen, priv, pub));
#elif MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P384
	return(mp_crypto_ecdsa_p384_keypair(seed, seedlen, priv, pub));
#elif MP_OTA_SIGN == MP_OTA_SIGN_LMS
	return(mp_crypto_lms_keypair(seed, seedlen, priv, pub));
#elif MP_OTA_SIGN == MP_OTA_SIGN_MLDSA
	return(mp_crypto_mldsa_keypair(seed, seedlen, priv, pub));
#elif MP_OTA_SIGN == MP_OTA_SIGN_SLHDSA
	return(mp_crypto_slh_keypair(seed, seedlen, priv, pub));
#else
	#error "MP_OTA_SIGN is not a known suite"
#endif
}

mp_ret_t mp_ota_pq_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub) {
#if MP_OTA_SIGN_PQ == MP_OTA_SIGN_NONE
	(void)seed;
	(void)seedlen;
	(void)priv;
	(void)pub;
	return(TRUE);
#elif MP_OTA_SIGN_PQ == MP_OTA_SIGN_MLDSA
	if(!seed || !priv || !pub || seedlen < MP_OTA_PQ_SEED)
		return(FALSE);
	return(mp_crypto_mldsa_keypair(seed, seedlen, priv, pub));
#elif MP_OTA_SIGN_PQ == MP_OTA_SIGN_SLHDSA
	if(!seed || !priv || !pub || seedlen < MP_OTA_PQ_SEED)
		return(FALSE);
	return(mp_crypto_slh_keypair(seed, seedlen, priv, pub));
#else
	#error "MP_OTA_SIGN_PQ is not a known suite"
#endif
}

mp_ret_t mp_ota_sign(void *priv, const void *msg, unsigned int len, uint8_t *sig) {
	unsigned int n;

	if(!priv || !sig || (len && !msg))
		return(FALSE);
#if MP_OTA_SIGN == MP_OTA_SIGN_ED25519
	n = mp_crypto_ed25519_sign(priv, msg, len, sig);
#elif MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P256
	n = mp_crypto_ecdsa_p256_sign(priv, msg, len, sig);
#elif MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P384
	n = mp_crypto_ecdsa_p384_sign(priv, msg, len, sig);
#elif MP_OTA_SIGN == MP_OTA_SIGN_LMS
	n = mp_crypto_lms_sign((mp_crypto_lms_priv_t *)priv, msg, len, sig);
#elif MP_OTA_SIGN == MP_OTA_SIGN_MLDSA
	n = mp_crypto_mldsa_sign(priv, msg, len, sig);
#elif MP_OTA_SIGN == MP_OTA_SIGN_SLHDSA
	n = mp_crypto_slh_sign(priv, msg, len, sig);
#else
	#error "MP_OTA_SIGN is not a known suite"
#endif
	return(full(n, MP_OTA_SIGN_SIG, sig));
}

mp_bool_t mp_ota_sign_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	if(!pub || !sig || siglen != MP_OTA_SIGN_SIG || (len && !msg))
		return(NO);
#if MP_OTA_SIGN == MP_OTA_SIGN_ED25519
	return(mp_crypto_ed25519_verify(pub, msg, len, sig, siglen));
#elif MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P256
	return(mp_crypto_ecdsa_p256_verify(pub, msg, len, sig, siglen));
#elif MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P384
	return(mp_crypto_ecdsa_p384_verify(pub, msg, len, sig, siglen));
#elif MP_OTA_SIGN == MP_OTA_SIGN_LMS
	return(mp_crypto_lms_verify(pub, msg, len, sig, siglen));
#elif MP_OTA_SIGN == MP_OTA_SIGN_MLDSA
	return(mp_crypto_mldsa_verify(pub, msg, len, sig, siglen));
#elif MP_OTA_SIGN == MP_OTA_SIGN_SLHDSA
	return(mp_crypto_slh_verify(pub, msg, len, sig, siglen));
#else
	#error "MP_OTA_SIGN is not a known suite"
#endif
}

mp_ret_t mp_ota_pq_sign(void *priv, const void *msg, unsigned int len, uint8_t *sig) {
#if MP_OTA_SIGN_PQ == MP_OTA_SIGN_NONE
	(void)priv;
	(void)msg;
	(void)len;
	(void)sig;
	return(TRUE);
#else
	unsigned int n;

	if(!priv || !sig || (len && !msg))
		return(FALSE);
	#if MP_OTA_SIGN_PQ == MP_OTA_SIGN_MLDSA
	n = mp_crypto_mldsa_sign(priv, msg, len, sig);
	#elif MP_OTA_SIGN_PQ == MP_OTA_SIGN_SLHDSA
	n = mp_crypto_slh_sign(priv, msg, len, sig);
	#else
		#error "MP_OTA_SIGN_PQ is not a known suite"
	#endif
	return(full(n, MP_OTA_PQ_SIG, sig));
#endif
}

mp_bool_t mp_ota_pq_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
#if MP_OTA_SIGN_PQ == MP_OTA_SIGN_NONE
	(void)pub;
	(void)msg;
	(void)len;
	(void)sig;
	(void)siglen;
	return(YES);
#else
	if(!pub || !sig || siglen != MP_OTA_PQ_SIG || (len && !msg))
		return(NO);
	#if MP_OTA_SIGN_PQ == MP_OTA_SIGN_MLDSA
	return(mp_crypto_mldsa_verify(pub, msg, len, sig, siglen));
	#elif MP_OTA_SIGN_PQ == MP_OTA_SIGN_SLHDSA
	return(mp_crypto_slh_verify(pub, msg, len, sig, siglen));
	#else
		#error "MP_OTA_SIGN_PQ is not a known suite"
	#endif
#endif
}

#endif
