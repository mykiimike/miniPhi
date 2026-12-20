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

#ifdef SUPPORT_COMMON_CRYPTO_SIGN

/**
@defgroup mpCommonSign Signature API

@ingroup mpCommon

@brief Any signature of the build, picked by name

@code
uint8_t priv[MP_CRYPTO_SIGN_PRIV_MAX];
uint8_t pub[MP_CRYPTO_SIGN_PUB_MAX];
uint8_t sig[MP_CRYPTO_SIGN_SIG_MAX];
unsigned int n;

if(mp_crypto_sign_keypair("Ed25519", seed, 32, priv, pub) == TRUE) {
	n = mp_crypto_sign("Ed25519", priv, msg, len, sig);
	if(n && mp_crypto_sign_verify("Ed25519", pub, msg, len, sig, n) == YES)
		;
}
@endcode

The caller owns every buffer, so this module keeps no context of its own.
A new algorithm needs an entry in the table below. Its fuse callback is
NULL when it does not support a fuse slot.

@{
*/

#define _MP_CRYPTO_SIGN_ENTRY(id, name, label, priv, pub, sig, sign_to) \
	{ name, label, priv, pub, sig, mp_crypto_##id##_keypair, mp_crypto_##id##_sign, mp_crypto_##id##_verify, mp_crypto_##id##_sign_fuse, sign_to }

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_LMS
/* The table types the key as const. LMS reserves the next leaf in it.
 * priv must be an mp_crypto_lms_priv_t whose persist is already set. */
static unsigned int _mp_crypto_sign_lms(const void *priv, const void *msg, unsigned int len, uint8_t *sig) {
	return(mp_crypto_lms_sign((mp_crypto_lms_priv_t *)priv, msg, len, sig));
}
#endif

static const mp_crypto_sign_algo_t _mp_crypto_sign_algos[] = {
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ED25519
	_MP_CRYPTO_SIGN_ENTRY(ed25519, "ED25519", "Ed25519", MP_CRYPTO_ED25519_PRIV, MP_CRYPTO_ED25519_PUB, MP_CRYPTO_ED25519_SIG, mp_crypto_ed25519_sign_to),
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_EDDSA_ED448
	{ "ED448", "Ed448", MP_CRYPTO_ED448_PRIV, MP_CRYPTO_ED448_PUB, MP_CRYPTO_ED448_SIG, mp_crypto_ed448_keypair, mp_crypto_ed448_sign, mp_crypto_ed448_verify, NULL, mp_crypto_ed448_sign_to },
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P256
	_MP_CRYPTO_SIGN_ENTRY(ecdsa_p256, "ECDSA_P256", "ECDSA P-256", MP_CRYPTO_ECDSA_P256_PRIV, MP_CRYPTO_ECDSA_P256_PUB, MP_CRYPTO_ECDSA_P256_SIG, mp_crypto_ecdsa_p256_sign_to),
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P384
	{ "ECDSA_P384", "ECDSA P-384", MP_CRYPTO_ECDSA_P384_PRIV, MP_CRYPTO_ECDSA_P384_PUB, MP_CRYPTO_ECDSA_P384_SIG, mp_crypto_ecdsa_p384_keypair, mp_crypto_ecdsa_p384_sign, mp_crypto_ecdsa_p384_verify, NULL, mp_crypto_ecdsa_p384_sign_to },
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P521
	{ "ECDSA_P521", "ECDSA P-521", MP_CRYPTO_ECDSA_P521_PRIV, MP_CRYPTO_ECDSA_P521_PUB, MP_CRYPTO_ECDSA_P521_SIG, mp_crypto_ecdsa_p521_keypair, mp_crypto_ecdsa_p521_sign, mp_crypto_ecdsa_p521_verify, NULL, mp_crypto_ecdsa_p521_sign_to },
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_SM2
	{ "SM2", "SM2", MP_CRYPTO_SM2_PRIV, MP_CRYPTO_SM2_PUB, MP_CRYPTO_SM2_SIG, mp_crypto_sm2_keypair, mp_crypto_sm2_sign, mp_crypto_sm2_verify, NULL, mp_crypto_sm2_sign_to },
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_SECP256K1
	{ "ECDSA_SECP256K1", "ECDSA secp256k1", MP_CRYPTO_ECDSA_SECP256K1_PRIV, MP_CRYPTO_ECDSA_SECP256K1_PUB, MP_CRYPTO_ECDSA_SECP256K1_SIG, mp_crypto_ecdsa_secp256k1_keypair, mp_crypto_ecdsa_secp256k1_sign, mp_crypto_ecdsa_secp256k1_verify, NULL, mp_crypto_ecdsa_secp256k1_sign_to },
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP256R1
	{ "ECDSA_BRAINPOOLP256R1", "ECDSA brainpoolP256r1", MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PRIV, MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PUB, MP_CRYPTO_ECDSA_BRAINPOOLP256R1_SIG, mp_crypto_ecdsa_brainpoolp256r1_keypair, mp_crypto_ecdsa_brainpoolp256r1_sign, mp_crypto_ecdsa_brainpoolp256r1_verify, NULL, mp_crypto_ecdsa_brainpoolp256r1_sign_to },
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP384R1
	{ "ECDSA_BRAINPOOLP384R1", "ECDSA brainpoolP384r1", MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PRIV, MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PUB, MP_CRYPTO_ECDSA_BRAINPOOLP384R1_SIG, mp_crypto_ecdsa_brainpoolp384r1_keypair, mp_crypto_ecdsa_brainpoolp384r1_sign, mp_crypto_ecdsa_brainpoolp384r1_verify, NULL, mp_crypto_ecdsa_brainpoolp384r1_sign_to },
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP512R1
	{ "ECDSA_BRAINPOOLP512R1", "ECDSA brainpoolP512r1", MP_CRYPTO_ECDSA_BRAINPOOLP512R1_PRIV, MP_CRYPTO_ECDSA_BRAINPOOLP512R1_PUB, MP_CRYPTO_ECDSA_BRAINPOOLP512R1_SIG, mp_crypto_ecdsa_brainpoolp512r1_keypair, mp_crypto_ecdsa_brainpoolp512r1_sign, mp_crypto_ecdsa_brainpoolp512r1_verify, NULL, mp_crypto_ecdsa_brainpoolp512r1_sign_to },
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_RSA
	_MP_CRYPTO_SIGN_ENTRY(rsa, "RSA", "RSA", MP_CRYPTO_RSA_PRIV, MP_CRYPTO_RSA_PUB, MP_CRYPTO_RSA_SIG, NULL),
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_LMS
	{ "LMS", "LMS (RFC 8554)", sizeof(mp_crypto_lms_priv_t), MP_CRYPTO_LMS_PUB, MP_CRYPTO_LMS_SIG, mp_crypto_lms_keypair, _mp_crypto_sign_lms, mp_crypto_lms_verify, mp_crypto_lms_sign_fuse, NULL },
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_UOV
	{ "UOV", "UOV", MP_CRYPTO_UOV_PRIV, MP_CRYPTO_UOV_PK, MP_CRYPTO_UOV_SIG, mp_crypto_uov_keypair, mp_crypto_uov_sign, mp_crypto_uov_verify, NULL, mp_crypto_uov_sign_to },
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_SLH
	_MP_CRYPTO_SIGN_ENTRY(slh, "SLH", "SLH-DSA (FIPS 205)", MP_CRYPTO_SLH_SK_SIZE, MP_CRYPTO_SLH_PK_SIZE, MP_CRYPTO_SLH_SIG_SIZE, NULL),
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_MAYO
	{ "MAYO", "MAYO", MP_CRYPTO_MAYO_PRIV, MP_CRYPTO_MAYO_PK_SIZE, MP_CRYPTO_MAYO_SIG_SIZE, mp_crypto_mayo_keypair, mp_crypto_mayo_sign, mp_crypto_mayo_verify, NULL, mp_crypto_mayo_sign_to },
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_MLDSA
	_MP_CRYPTO_SIGN_ENTRY(mldsa, "MLDSA", "ML-DSA (FIPS 204)", MP_CRYPTO_MLDSA_PRIV, MP_CRYPTO_MLDSA_PK_SIZE, MP_CRYPTO_MLDSA_SIG_SIZE, mp_crypto_mldsa_sign_to),
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_FNDSA
	{ "FNDSA", "FN-DSA", MP_CRYPTO_FNDSA_PRIV, MP_CRYPTO_FNDSA_PK_SIZE, MP_CRYPTO_FNDSA_SIG_SIZE, mp_crypto_fndsa_keypair, mp_crypto_fndsa_sign, mp_crypto_fndsa_verify, NULL, mp_crypto_fndsa_sign_to },
#endif
	{ NULL, NULL, 0, 0, 0, NULL, NULL, NULL, NULL, NULL },
};

#define _MP_CRYPTO_SIGN_COUNT ((int)(sizeof(_mp_crypto_sign_algos) / sizeof(_mp_crypto_sign_algos[0])) - 1)

static int _mp_crypto_sign_same(const char *a, const char *b) {
	char x, y;

	while(*a && *b) {
		x = *a++;
		y = *b++;
		if(x >= 'a' && x <= 'z')
			x -= 'a' - 'A';
		if(y >= 'a' && y <= 'z')
			y -= 'a' - 'A';
		if(x != y)
			return(0);
	}
	return(*a == *b);
}

/**
 * @brief Number of algorithms in the build
 */
int mp_crypto_sign_count(void) {
	return(_MP_CRYPTO_SIGN_COUNT);
}

/**
 * @brief Algorithm at index, NULL past the end
 *
 * @param[in] index From 0 to mp_crypto_sign_count() - 1
 */
const mp_crypto_sign_algo_t *mp_crypto_sign_at(int index) {
	if(index < 0 || index >= _MP_CRYPTO_SIGN_COUNT)
		return(NULL);
	return(&_mp_crypto_sign_algos[index]);
}

/**
 * @brief Algorithm by name
 *
 * @param[in] name Module name or label, any case: "ED25519", "ed25519"
 * @return NULL when the build does not carry it
 */
const mp_crypto_sign_algo_t *mp_crypto_sign_find(const char *name) {
	int n;

	if(!name)
		return(NULL);
	for(n = 0; n < _MP_CRYPTO_SIGN_COUNT; n++) {
		if(_mp_crypto_sign_same(name, _mp_crypto_sign_algos[n].name) || _mp_crypto_sign_same(name, _mp_crypto_sign_algos[n].label))
			return(&_mp_crypto_sign_algos[n]);
	}
	return(NULL);
}

/**
 * @brief Build a key pair
 *
 * @param[in] name Module name or label, any case
 * @param[in] seed Entropy; each algorithm says how many bytes it needs
 * @param[out] priv At least the algorithm's privSize
 * @param[out] pub At least the algorithm's pubSize
 * @return FALSE when name is unknown or the seed is too short
 */
mp_ret_t mp_crypto_sign_keypair(const char *name, const void *seed, unsigned int seedlen, void *priv, void *pub) {
	const mp_crypto_sign_algo_t *algo = mp_crypto_sign_find(name);

	if(!algo)
		return(FALSE);
	return(algo->keypair(seed, seedlen, priv, pub));
}

/**
 * @brief Sign
 *
 * @param[in] name Module name or label, any case
 * @param[out] sig At least the algorithm's sigSize
 * @return Bytes written, 0 when name is unknown or the key cannot sign.
 * LMS writes q through priv. That key's persist callback must already be set.
 * With MP_CRYPTO_SCA, ECDSA P-256, Ed25519 and ML-DSA write refreshed shares
 * back through priv; mp_crypto_sign_to() leaves it untouched.
 */
unsigned int mp_crypto_sign(const char *name, const void *priv, const void *msg, unsigned int len, uint8_t *sig) {
	const mp_crypto_sign_algo_t *algo = mp_crypto_sign_find(name);

	if(!algo)
		return(0);
	return(algo->sign(priv, msg, len, sig));
}

/**
 * @brief Sign from one key slot into another
 *
 * priv is never written. The refreshed key goes to priv_out, so a key kept
 * in two persistent slots switches only after a successful call. An
 * algorithm with no masked key signs a copy made in priv_out. LMS is
 * refused: its state must advance in the key it signs with.
 *
 * @param[in] name Module name or label, any case
 * @param[in] priv The algorithm's privSize bytes
 * @param[out] priv_out privSize bytes, not overlapping priv or sig
 * @param[out] sig At least the algorithm's sigSize
 * @return Bytes written, 0 when name is unknown, LMS, the buffers overlap or the key cannot sign
 */
unsigned int mp_crypto_sign_to(const char *name, const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	const mp_crypto_sign_algo_t *algo = mp_crypto_sign_find(name);
	const uint8_t *a = priv;
	uint8_t *b = priv_out;

	if(!algo || !a || !b || !sig || _mp_crypto_sign_same(algo->name, "LMS"))
		return(0);
	if(a < b + algo->privSize && b < a + algo->privSize)
		return(0);
	if(sig < b + algo->privSize && b < sig + algo->sigSize)
		return(0);
	if(algo->sign_to)
		return(algo->sign_to(priv, priv_out, msg, len, sig));
	memcpy(b, a, algo->privSize);
	return(algo->sign(b, msg, len, sig));
}

/**
 * @brief Sign with a fuse slot
 *
 * @param[in] name Module name or label, any case
 * @param[in] fuse Slot the algorithm names
 * @param[in] wrapped That algorithm's wrapped key
 * @param[in] wrappedlen Byte length of wrapped
 * @param[in] msg Message
 * @param[in] len Message length
 * @param[out] sig At least the algorithm's sigSize
 * @return Bytes written, 0 when name is unknown, the algorithm has no fuse path, or the slot refuses
 */
unsigned int mp_crypto_sign_fuse(const char *name, const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig) {
	const mp_crypto_sign_algo_t *algo = mp_crypto_sign_find(name);

	if(!algo || !algo->sign_fuse)
		return(0);
	return(algo->sign_fuse(fuse, wrapped, wrappedlen, msg, len, sig));
}

/**
 * @brief Check a signature
 *
 * @param[in] name Module name or label, any case
 * @return YES when it checks, NO otherwise
 */
mp_bool_t mp_crypto_sign_verify(const char *name, const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	const mp_crypto_sign_algo_t *algo = mp_crypto_sign_find(name);

	if(!algo)
		return(NO);
	return(algo->verify(pub, msg, len, sig, siglen));
}

/**@}*/

#endif
