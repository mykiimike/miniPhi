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
#ifdef SUPPORT_COMMON_CRYPTO_SELFTEST

#ifndef _HAVE_MP_COMMON_SELFTEST_H
	#define _HAVE_MP_COMMON_SELFTEST_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonSelftest
	 * @{
	 */

	typedef struct mp_crypto_selftest_s mp_crypto_selftest_t;

	/** one known-answer check the build kept */
	struct mp_crypto_selftest_s {
		/** module name, "AES" */
		const char *name;
		const char *label;
		/** cipher, hash, mac, kdf or kem */
		const char *family;
		/** YES when the known answer matches */
		mp_bool_t (*run)(void);
	};

	/** @} */

	int mp_crypto_selftest_count(void);
	const mp_crypto_selftest_t *mp_crypto_selftest_at(int index);
	/** NULL when this build left that algorithm's self-test off, or does not carry the algorithm */
	const mp_crypto_selftest_t *mp_crypto_selftest_find(const char *name);
	/**
	 * Runs the known answer of name ("AES", "SHA256").
	 * YES when it matches. NO when it does not, or when that self-test is not in this build.
	 * Prints the name, then passed or failed and the microseconds the check took.
	 * The call is the app's: nothing here runs at boot.
	 * The check uses the public API, so an accelerator that accepted the operation is what is checked.
	 */
	mp_bool_t mp_crypto_selftest(const char *name);
	/** microseconds of the last check, the comparison only */
	unsigned long mp_crypto_selftest_last_us(void);
	/** sysinfo passes its kernel so the differential can call mp_clock_level(); NULL skips that */
	void mp_crypto_selftest_hw_kernel(mp_kernel_t *kernel);

	/** YES when the n bytes match. The expected answer is public. */
	static inline mp_bool_t mp_crypto_selftest_equal(const void *got, const void *expect, unsigned int n) {
		const uint8_t *a = got;
		const uint8_t *b = expect;
		unsigned int i;
		uint8_t diff = 0;

		if(!a || !b)
			return(NO);
		for(i = 0; i < n; i++)
			diff |= (uint8_t)(a[i] ^ b[i]);
		return(diff == 0 ? YES : NO);
	}

	#if defined(MP_CRYPTO_SELFTEST_AES) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_AES)
		mp_bool_t mp_crypto_selftest_aes(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_CHACHA20) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_CHACHA20)
		mp_bool_t mp_crypto_selftest_chacha20(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_XTS) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_XTS) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_AES)
		mp_bool_t mp_crypto_selftest_xts(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_SHA1) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA1)
		mp_bool_t mp_crypto_selftest_sha1(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_SHA256) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256)
		mp_bool_t mp_crypto_selftest_sha256(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_SHA384) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA384)
		mp_bool_t mp_crypto_selftest_sha384(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_SHA512) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA512)
		mp_bool_t mp_crypto_selftest_sha512(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_BLAKE2S) && defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S)
		mp_bool_t mp_crypto_selftest_blake2s(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_BLAKE2B) && defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2) && MP_CRYPTO_BLAKE2B
		mp_bool_t mp_crypto_selftest_blake2b(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_BLAKE3) && defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE3)
		mp_bool_t mp_crypto_selftest_blake3(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_SHAKE) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHAKE)
		mp_bool_t mp_crypto_selftest_shake(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_HMAC) && defined(SUPPORT_COMMON_CRYPTO_MAC_HMAC) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256)
		mp_bool_t mp_crypto_selftest_hmac(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_ARGON2) && defined(SUPPORT_COMMON_CRYPTO_KDF_ARGON2)
		mp_bool_t mp_crypto_selftest_argon2(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_HKDF) && defined(SUPPORT_COMMON_CRYPTO_KDF_HKDF) && defined(SUPPORT_COMMON_CRYPTO_MAC_HMAC) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256)
		mp_bool_t mp_crypto_selftest_hkdf(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_PBKDF2) && defined(SUPPORT_COMMON_CRYPTO_KDF_PBKDF2) && defined(SUPPORT_COMMON_CRYPTO_MAC_HMAC) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256)
		mp_bool_t mp_crypto_selftest_pbkdf2(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_SCRYPT) && defined(SUPPORT_COMMON_CRYPTO_KDF_SCRYPT) && defined(SUPPORT_COMMON_CRYPTO_KDF_PBKDF2) && defined(SUPPORT_COMMON_CRYPTO_MAC_HMAC) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256)
		mp_bool_t mp_crypto_selftest_scrypt(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_SP800108) && defined(SUPPORT_COMMON_CRYPTO_KDF_SP800108) && defined(SUPPORT_COMMON_CRYPTO_MAC_HMAC) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256)
		mp_bool_t mp_crypto_selftest_sp800108(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_POLY1305) && defined(SUPPORT_COMMON_CRYPTO_MAC_POLY1305)
		mp_bool_t mp_crypto_selftest_poly1305(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_ASCON_HASH) && defined(SUPPORT_COMMON_CRYPTO_HASH_ASCON)
		mp_bool_t mp_crypto_selftest_ascon_hash(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_ASCON_AEAD) && defined(SUPPORT_COMMON_CRYPTO_MODE_ASCON)
		mp_bool_t mp_crypto_selftest_ascon_aead(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_ISAP) && defined(SUPPORT_COMMON_CRYPTO_MODE_ISAP)
		mp_bool_t mp_crypto_selftest_isap(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_SM3) && defined(SUPPORT_COMMON_CRYPTO_HASH_SM3)
		mp_bool_t mp_crypto_selftest_sm3(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_CAMELLIA) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_CAMELLIA)
		mp_bool_t mp_crypto_selftest_camellia(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_SM4) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_SM4)
		mp_bool_t mp_crypto_selftest_sm4(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_ARIA) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_ARIA)
		mp_bool_t mp_crypto_selftest_aria(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_TWOFISH) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_TWOFISH)
		mp_bool_t mp_crypto_selftest_twofish(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_SERPENT) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_SERPENT)
		mp_bool_t mp_crypto_selftest_serpent(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_SIPHASH) && defined(SUPPORT_COMMON_CRYPTO_MAC_SIPHASH)
		mp_bool_t mp_crypto_selftest_siphash(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_CMAC) && defined(SUPPORT_COMMON_CRYPTO_MAC_CMAC)
		mp_bool_t mp_crypto_selftest_cmac(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_KMAC) && defined(SUPPORT_COMMON_CRYPTO_MAC_KMAC)
		mp_bool_t mp_crypto_selftest_kmac(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_ECDSA_P384) && defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P384)
		mp_bool_t mp_crypto_selftest_ecdsa_p384(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_ECDSA_P521) && defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P521)
		mp_bool_t mp_crypto_selftest_ecdsa_p521(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_ECDSA_SECP256K1) && defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_SECP256K1)
		mp_bool_t mp_crypto_selftest_ecdsa_secp256k1(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_ECDSA_BRAINPOOLP256R1) && defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP256R1)
		mp_bool_t mp_crypto_selftest_ecdsa_brainpoolp256r1(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_ECDSA_BRAINPOOLP384R1) && defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP384R1)
		mp_bool_t mp_crypto_selftest_ecdsa_brainpoolp384r1(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_ECDSA_BRAINPOOLP512R1) && defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP512R1)
		mp_bool_t mp_crypto_selftest_ecdsa_brainpoolp512r1(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_SM2) && defined(SUPPORT_COMMON_CRYPTO_SIGN_SM2)
		mp_bool_t mp_crypto_selftest_sm2(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_ED448) && defined(SUPPORT_COMMON_CRYPTO_SIGN_EDDSA_ED448)
		mp_bool_t mp_crypto_selftest_ed448(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_MAYO) && defined(SUPPORT_COMMON_CRYPTO_SIGN_MAYO)
		mp_bool_t mp_crypto_selftest_mayo(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_UOV) && defined(SUPPORT_COMMON_CRYPTO_SIGN_UOV)
		mp_bool_t mp_crypto_selftest_uov(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_FNDSA) && defined(SUPPORT_COMMON_CRYPTO_SIGN_FNDSA)
		mp_bool_t mp_crypto_selftest_fndsa(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_DECAF448) && defined(SUPPORT_COMMON_CRYPTO_ECC_DECAF448)
		mp_bool_t mp_crypto_selftest_decaf448(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_BLS12_381) && defined(SUPPORT_COMMON_CRYPTO_ECC_BLS12_381)
		mp_bool_t mp_crypto_selftest_bls12_381(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_MLKEM) && defined(SUPPORT_COMMON_CRYPTO_KEM_MLKEM)
		mp_bool_t mp_crypto_selftest_mlkem(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_FRODO) && defined(SUPPORT_COMMON_CRYPTO_KEM_FRODO)
		mp_bool_t mp_crypto_selftest_frodo(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_HQC) && defined(SUPPORT_COMMON_CRYPTO_KEM_HQC)
		mp_bool_t mp_crypto_selftest_hqc(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_X25519) && defined(SUPPORT_COMMON_CRYPTO_KEM_X25519)
		mp_bool_t mp_crypto_selftest_x25519(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_X448) && defined(SUPPORT_COMMON_CRYPTO_KEM_X448)
		mp_bool_t mp_crypto_selftest_x448(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_RSAKEM) && defined(SUPPORT_COMMON_CRYPTO_KEM_RSAKEM) && defined(SUPPORT_COMMON_CRYPTO_SIGN_RSA)
		mp_bool_t mp_crypto_selftest_rsakem(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_P256) && defined(SUPPORT_COMMON_CRYPTO_KEM_P256)
		mp_bool_t mp_crypto_selftest_p256(void);
	#endif

	#if defined(MP_CRYPTO_SELFTEST_SHA1) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA1) && defined(MP_ARCH_SHA1)
		mp_bool_t mp_crypto_selftest_hw_sha1(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_SHA256) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256) && defined(MP_ARCH_SHA256)
		mp_bool_t mp_crypto_selftest_hw_sha256(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_SHA384) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA384) && defined(MP_ARCH_SHA384)
		mp_bool_t mp_crypto_selftest_hw_sha384(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_SHA512) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA512) && defined(MP_ARCH_SHA512)
		mp_bool_t mp_crypto_selftest_hw_sha512(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_BLAKE2S) && defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S) && defined(MP_ARCH_BLAKE2S)
		mp_bool_t mp_crypto_selftest_hw_blake2s(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_AES) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_AES) && defined(MP_ARCH_AES)
		mp_bool_t mp_crypto_selftest_hw_aes(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_XTS) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_XTS) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_AES) && defined(MP_ARCH_AES)
		mp_bool_t mp_crypto_selftest_hw_xts(void);
	#endif
	#if defined(MP_CRYPTO_SELFTEST_HMAC) && defined(SUPPORT_COMMON_CRYPTO_MAC_HMAC) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256) && defined(MP_ARCH_HMAC)
		mp_bool_t mp_crypto_selftest_hw_hmac(void);
	#endif

#endif
#endif
