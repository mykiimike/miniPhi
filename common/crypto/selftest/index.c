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

#ifdef SUPPORT_COMMON_CRYPTO_SELFTEST

#include <crypto/selftest.h>
#include <string.h>

/**
@defgroup mpCommonSelftest Self-test

@ingroup mpCommon

@brief Known answers of the standalone algorithms

A switch per algorithm leaves the check out of the image.
The app calls mp_crypto_selftest() when it wants the check. Nothing here runs at boot.
The check calls the public API, so the accelerator is what gets checked when it accepted the operation.

@code
if(mp_crypto_selftest_find("AES") && mp_crypto_selftest("AES") != YES)
	mp_printk("AES self-test failed");
@endcode
*/

#if (defined(MP_CRYPTO_SELFTEST_BLAKE2S) && defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S)) || \
	(defined(MP_CRYPTO_SELFTEST_BLAKE2B) && defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2) && MP_CRYPTO_BLAKE2B)
/* The catalog has one BLAKE2 card; it runs every enabled variant check. */
static mp_bool_t _selftest_blake2(void) {
#if defined(MP_CRYPTO_SELFTEST_BLAKE2S) && defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S)
	if(mp_crypto_selftest_blake2s() != YES)
		return(NO);
#endif
#if defined(MP_CRYPTO_SELFTEST_BLAKE2B) && defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2) && MP_CRYPTO_BLAKE2B
	if(mp_crypto_selftest_blake2b() != YES)
		return(NO);
#endif
	return(YES);
}
#endif

static const mp_crypto_selftest_t _table[] = {
#if defined(MP_CRYPTO_SELFTEST_AES) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_AES)
	{ "AES", "AES", "cipher", mp_crypto_selftest_aes },
#endif
#if defined(MP_CRYPTO_SELFTEST_CAMELLIA) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_CAMELLIA)
	{ "CAMELLIA", "Camellia", "cipher", mp_crypto_selftest_camellia },
#endif
#if defined(MP_CRYPTO_SELFTEST_SM4) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_SM4)
	{ "SM4", "SM4", "cipher", mp_crypto_selftest_sm4 },
#endif
#if defined(MP_CRYPTO_SELFTEST_ARIA) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_ARIA)
	{ "ARIA", "ARIA", "cipher", mp_crypto_selftest_aria },
#endif
#if defined(MP_CRYPTO_SELFTEST_TWOFISH) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_TWOFISH)
	{ "TWOFISH", "Twofish", "cipher", mp_crypto_selftest_twofish },
#endif
#if defined(MP_CRYPTO_SELFTEST_SERPENT) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_SERPENT)
	{ "SERPENT", "Serpent", "cipher", mp_crypto_selftest_serpent },
#endif
#if defined(MP_CRYPTO_SELFTEST_CHACHA20) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_CHACHA20)
	{ "CHACHA20", "ChaCha20", "cipher", mp_crypto_selftest_chacha20 },
#endif
#if defined(MP_CRYPTO_SELFTEST_XTS) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_XTS) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_AES)
	{ "XTS", "XTS", "cipher", mp_crypto_selftest_xts },
#endif
#if defined(MP_CRYPTO_SELFTEST_SHA1) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA1)
	{ "SHA1", "SHA-1", "hash", mp_crypto_selftest_sha1 },
#endif
#if defined(MP_CRYPTO_SELFTEST_SHA256) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256)
	{ "SHA256", "SHA-256", "hash", mp_crypto_selftest_sha256 },
#endif
#if defined(MP_CRYPTO_SELFTEST_SHA384) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA384)
	{ "SHA384", "SHA-384", "hash", mp_crypto_selftest_sha384 },
#endif
#if defined(MP_CRYPTO_SELFTEST_SHA512) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA512)
	{ "SHA512", "SHA-512", "hash", mp_crypto_selftest_sha512 },
#endif
#if (defined(MP_CRYPTO_SELFTEST_BLAKE2S) && defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S)) || \
	(defined(MP_CRYPTO_SELFTEST_BLAKE2B) && defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2) && MP_CRYPTO_BLAKE2B)
	{ "BLAKE2", "BLAKE2", "hash", _selftest_blake2 },
#endif
#if defined(MP_CRYPTO_SELFTEST_BLAKE2S) && defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S)
	{ "BLAKE2S", "BLAKE2s", "hash", mp_crypto_selftest_blake2s },
#endif
#if defined(MP_CRYPTO_SELFTEST_BLAKE2B) && defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2) && MP_CRYPTO_BLAKE2B
	{ "BLAKE2B", "BLAKE2b", "hash", mp_crypto_selftest_blake2b },
#endif
#if defined(MP_CRYPTO_SELFTEST_BLAKE3) && defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE3)
	{ "BLAKE3", "BLAKE3", "hash", mp_crypto_selftest_blake3 },
#endif
#if defined(MP_CRYPTO_SELFTEST_SHAKE) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHAKE)
	{ "SHAKE", "SHA-3 / SHAKE", "hash", mp_crypto_selftest_shake },
#endif
#if defined(MP_CRYPTO_SELFTEST_SM3) && defined(SUPPORT_COMMON_CRYPTO_HASH_SM3)
	{ "SM3", "SM3", "hash", mp_crypto_selftest_sm3 },
#endif
#if defined(MP_CRYPTO_SELFTEST_ASCON_HASH) && defined(SUPPORT_COMMON_CRYPTO_HASH_ASCON)
	{ "ASCON_HASH", "Ascon-Hash256", "hash", mp_crypto_selftest_ascon_hash },
#endif
#if defined(MP_CRYPTO_SELFTEST_ASCON_AEAD) && defined(SUPPORT_COMMON_CRYPTO_MODE_ASCON)
	{ "ASCON_AEAD", "Ascon-AEAD128", "mode", mp_crypto_selftest_ascon_aead },
#endif
#if defined(MP_CRYPTO_SELFTEST_ISAP) && defined(SUPPORT_COMMON_CRYPTO_MODE_ISAP)
	{ "ISAP", "ISAP-A-128a", "mode", mp_crypto_selftest_isap },
#endif
#if defined(MP_CRYPTO_SELFTEST_HMAC) && defined(SUPPORT_COMMON_CRYPTO_MAC_HMAC) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256)
	{ "HMAC", "HMAC", "mac", mp_crypto_selftest_hmac },
#endif
#if defined(MP_CRYPTO_SELFTEST_ARGON2) && defined(SUPPORT_COMMON_CRYPTO_KDF_ARGON2)
	{ "ARGON2", "Argon2", "kdf", mp_crypto_selftest_argon2 },
#endif
#if defined(MP_CRYPTO_SELFTEST_HKDF) && defined(SUPPORT_COMMON_CRYPTO_KDF_HKDF) && defined(SUPPORT_COMMON_CRYPTO_MAC_HMAC) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256)
	{ "HKDF", "HKDF", "kdf", mp_crypto_selftest_hkdf },
#endif
#if defined(MP_CRYPTO_SELFTEST_PBKDF2) && defined(SUPPORT_COMMON_CRYPTO_KDF_PBKDF2) && defined(SUPPORT_COMMON_CRYPTO_MAC_HMAC) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256)
	{ "PBKDF2", "PBKDF2", "kdf", mp_crypto_selftest_pbkdf2 },
#endif
#if defined(MP_CRYPTO_SELFTEST_SCRYPT) && defined(SUPPORT_COMMON_CRYPTO_KDF_SCRYPT) && defined(SUPPORT_COMMON_CRYPTO_KDF_PBKDF2) && defined(SUPPORT_COMMON_CRYPTO_MAC_HMAC) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256)
	{ "SCRYPT", "scrypt", "kdf", mp_crypto_selftest_scrypt },
#endif
#if defined(MP_CRYPTO_SELFTEST_SP800108) && defined(SUPPORT_COMMON_CRYPTO_KDF_SP800108) && defined(SUPPORT_COMMON_CRYPTO_MAC_HMAC) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256)
	{ "SP800108", "SP 800-108", "kdf", mp_crypto_selftest_sp800108 },
#endif
#if defined(MP_CRYPTO_SELFTEST_POLY1305) && defined(SUPPORT_COMMON_CRYPTO_MAC_POLY1305)
	{ "POLY1305", "Poly1305", "mac", mp_crypto_selftest_poly1305 },
#endif
#if defined(MP_CRYPTO_SELFTEST_SIPHASH) && defined(SUPPORT_COMMON_CRYPTO_MAC_SIPHASH)
	{ "SIPHASH", "SipHash-2-4", "mac", mp_crypto_selftest_siphash },
#endif
#if defined(MP_CRYPTO_SELFTEST_CMAC) && defined(SUPPORT_COMMON_CRYPTO_MAC_CMAC)
	{ "CMAC", "AES-CMAC", "mac", mp_crypto_selftest_cmac },
#endif
#if defined(MP_CRYPTO_SELFTEST_KMAC) && defined(SUPPORT_COMMON_CRYPTO_MAC_KMAC)
	{ "KMAC", "KMAC", "mac", mp_crypto_selftest_kmac },
#endif
#if defined(MP_CRYPTO_SELFTEST_MLKEM) && defined(SUPPORT_COMMON_CRYPTO_KEM_MLKEM)
	{ "MLKEM", "ML-KEM", "kem", mp_crypto_selftest_mlkem },
#endif
#if defined(MP_CRYPTO_SELFTEST_FRODO) && defined(SUPPORT_COMMON_CRYPTO_KEM_FRODO)
	{ "FRODO", "FrodoKEM", "kem", mp_crypto_selftest_frodo },
#endif
#if defined(MP_CRYPTO_SELFTEST_HQC) && defined(SUPPORT_COMMON_CRYPTO_KEM_HQC)
	{ "HQC", MP_CRYPTO_HQC_LABEL, "kem", mp_crypto_selftest_hqc },
#endif
#if defined(MP_CRYPTO_SELFTEST_X25519) && defined(SUPPORT_COMMON_CRYPTO_KEM_X25519)
	{ "X25519", "X25519", "kem", mp_crypto_selftest_x25519 },
#endif
#if defined(MP_CRYPTO_SELFTEST_X448) && defined(SUPPORT_COMMON_CRYPTO_KEM_X448)
	{ "X448", "X448", "kem", mp_crypto_selftest_x448 },
#endif
#if defined(MP_CRYPTO_SELFTEST_RSAKEM) && defined(SUPPORT_COMMON_CRYPTO_KEM_RSAKEM) && defined(SUPPORT_COMMON_CRYPTO_SIGN_RSA)
	{ "RSAKEM", "RSA-KEM", "kem", mp_crypto_selftest_rsakem },
#endif
#if defined(MP_CRYPTO_SELFTEST_P256) && defined(SUPPORT_COMMON_CRYPTO_KEM_P256)
	{ "P256", "P-256", "kem", mp_crypto_selftest_p256 },
#endif
#if defined(MP_CRYPTO_SELFTEST_ECDSA_P384) && defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P384)
	{ "ECDSA_P384", "ECDSA P-384 verification", "sign", mp_crypto_selftest_ecdsa_p384 },
#endif
#if defined(MP_CRYPTO_SELFTEST_ECDSA_P521) && defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P521)
	{ "ECDSA_P521", "ECDSA P-521 verification", "sign", mp_crypto_selftest_ecdsa_p521 },
#endif
#if defined(MP_CRYPTO_SELFTEST_ECDSA_SECP256K1) && defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_SECP256K1)
	{ "ECDSA_SECP256K1", "ECDSA secp256k1 verification", "sign", mp_crypto_selftest_ecdsa_secp256k1 },
#endif
#if defined(MP_CRYPTO_SELFTEST_ECDSA_BRAINPOOLP256R1) && defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP256R1)
	{ "ECDSA_BRAINPOOLP256R1", "ECDSA brainpoolP256r1 verification", "sign", mp_crypto_selftest_ecdsa_brainpoolp256r1 },
#endif
#if defined(MP_CRYPTO_SELFTEST_ECDSA_BRAINPOOLP384R1) && defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP384R1)
	{ "ECDSA_BRAINPOOLP384R1", "ECDSA brainpoolP384r1 verification", "sign", mp_crypto_selftest_ecdsa_brainpoolp384r1 },
#endif
#if defined(MP_CRYPTO_SELFTEST_ECDSA_BRAINPOOLP512R1) && defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP512R1)
	{ "ECDSA_BRAINPOOLP512R1", "ECDSA brainpoolP512r1 verification", "sign", mp_crypto_selftest_ecdsa_brainpoolp512r1 },
#endif
#if defined(MP_CRYPTO_SELFTEST_SM2) && defined(SUPPORT_COMMON_CRYPTO_SIGN_SM2)
	{ "SM2", "SM2 verification", "sign", mp_crypto_selftest_sm2 },
#endif
#if defined(MP_CRYPTO_SELFTEST_ED448) && defined(SUPPORT_COMMON_CRYPTO_SIGN_EDDSA_ED448)
	{ "ED448", "Ed448 verification", "sign", mp_crypto_selftest_ed448 },
#endif
#if defined(MP_CRYPTO_SELFTEST_MAYO) && defined(SUPPORT_COMMON_CRYPTO_SIGN_MAYO)
	{ "MAYO", "MAYO verification", "sign", mp_crypto_selftest_mayo },
#endif
#if defined(MP_CRYPTO_SELFTEST_UOV) && defined(SUPPORT_COMMON_CRYPTO_SIGN_UOV)
	{ "UOV", "UOV verification", "sign", mp_crypto_selftest_uov },
#endif
#if defined(MP_CRYPTO_SELFTEST_FNDSA) && defined(SUPPORT_COMMON_CRYPTO_SIGN_FNDSA)
	{ "FNDSA", "FN-DSA verification", "sign", mp_crypto_selftest_fndsa },
#endif
#if defined(MP_CRYPTO_SELFTEST_DECAF448) && defined(SUPPORT_COMMON_CRYPTO_ECC_DECAF448)
	{ "DECAF448", "Decaf448 generator encoding", "ecc", mp_crypto_selftest_decaf448 },
#endif
#if defined(MP_CRYPTO_SELFTEST_BLS12_381) && defined(SUPPORT_COMMON_CRYPTO_ECC_BLS12_381)
	{ "BLS12_381", "BLS12-381 generator encoding", "ecc", mp_crypto_selftest_bls12_381 },
#endif
#if defined(MP_CRYPTO_SELFTEST_SHA1) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA1) && defined(MP_ARCH_SHA1)
	{ "SHA1HW", "SHA-1 hw/sw", "hash", mp_crypto_selftest_hw_sha1 },
#endif
#if defined(MP_CRYPTO_SELFTEST_SHA256) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256) && defined(MP_ARCH_SHA256)
	{ "SHA256HW", "SHA-256 hw/sw", "hash", mp_crypto_selftest_hw_sha256 },
#endif
#if defined(MP_CRYPTO_SELFTEST_SHA384) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA384) && defined(MP_ARCH_SHA384)
	{ "SHA384HW", "SHA-384 hw/sw", "hash", mp_crypto_selftest_hw_sha384 },
#endif
#if defined(MP_CRYPTO_SELFTEST_SHA512) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA512) && defined(MP_ARCH_SHA512)
	{ "SHA512HW", "SHA-512 hw/sw", "hash", mp_crypto_selftest_hw_sha512 },
#endif
#if defined(MP_CRYPTO_SELFTEST_BLAKE2S) && defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S) && defined(MP_ARCH_BLAKE2S)
	{ "BLAKE2SHW", "BLAKE2s hw/sw", "hash", mp_crypto_selftest_hw_blake2s },
#endif
#if defined(MP_CRYPTO_SELFTEST_AES) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_AES) && defined(MP_ARCH_AES)
	{ "AESHW", "AES hw/sw", "cipher", mp_crypto_selftest_hw_aes },
#endif
#if defined(MP_CRYPTO_SELFTEST_XTS) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_XTS) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_AES) && defined(MP_ARCH_AES)
	{ "XTSHW", "XTS hw/sw", "cipher", mp_crypto_selftest_hw_xts },
#endif
#if defined(MP_CRYPTO_SELFTEST_HMAC) && defined(SUPPORT_COMMON_CRYPTO_MAC_HMAC) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256) && defined(MP_ARCH_HMAC)
	{ "HMACHW", "HMAC hw/sw", "mac", mp_crypto_selftest_hw_hmac },
#endif
	{ NULL, NULL, NULL, NULL },
};

/**
 * @brief How many self-tests this build kept
 * @return The count, zero when every switch is off or the algorithms are absent
 */
int mp_crypto_selftest_count(void) {
	return((int)(sizeof(_table) / sizeof(_table[0])) - 1);
}

/**
 * @brief One self-test by position
 * @param[in] index From zero to the count minus one
 * @return NULL when index is outside that
 */
const mp_crypto_selftest_t *mp_crypto_selftest_at(int index) {
	if(index < 0 || index >= mp_crypto_selftest_count())
		return(NULL);
	return(&_table[index]);
}

/**
 * @brief Find a self-test by its module name
 * @param[in] name "AES", "SHA256"
 * @return NULL when this build does not carry that check
 */
const mp_crypto_selftest_t *mp_crypto_selftest_find(const char *name) {
	int n;

	if(!name)
		return(NULL);
	for(n = 0; n < mp_crypto_selftest_count(); n++)
		if(strcmp(_table[n].name, name) == 0)
			return(&_table[n]);
	return(NULL);
}

/**
 * @brief Run one known-answer check
 * @param[in] name Module name, "AES"
 * @return YES when the answer matches. NO when it does not, or the check is not in this build.
 * Prints the label, then passed or failed and the microseconds the check took.
 * A missing name stays silent.
 */
static unsigned long _us;

unsigned long mp_crypto_selftest_last_us(void) {
	return(_us);
}

mp_bool_t mp_crypto_selftest(const char *name) {
	const mp_crypto_selftest_t *test = mp_crypto_selftest_find(name);
	unsigned long t0;
	mp_bool_t ok;

	_us = 0;
	if(!test || !test->run)
		return(NO);
	mp_printk("SELFTEST: %s", test->label);
	t0 = mp_clock_us();
	ok = test->run() == YES ? YES : NO;
	_us = mp_clock_us() - t0;
	mp_printk("SELFTEST: %s %s %lu us", test->label, ok == YES ? "passed" : "failed", _us);
	return(ok);
}

#endif
