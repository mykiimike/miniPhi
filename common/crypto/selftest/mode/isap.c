/* miniPhi - RTOS, GPL-3.0-or-later */
#include <mp.h>

#if defined(MP_CRYPTO_SELFTEST_ISAP) && defined(SUPPORT_COMMON_CRYPTO_MODE_ISAP)

#include <crypto/isap.h>
#include <crypto/selftest.h>

mp_bool_t mp_crypto_selftest_isap(void) {
	/* ISAP-A-128a, LWC_AEAD_KAT count 1: empty plaintext and associated data. */
	static const uint8_t expected[MP_CRYPTO_ISAP_TAG] = {
		0x7b, 0x94, 0xef, 0x35, 0xae, 0x55, 0xab, 0x27, 0x2c, 0x9c, 0x44, 0xd6, 0xc1, 0xcf, 0x01, 0x02,
	};
	uint8_t key[MP_CRYPTO_ISAP_KEY], nonce[MP_CRYPTO_ISAP_NONCE], tag[MP_CRYPTO_ISAP_TAG];
	uint8_t pt = 0x00, ct = 0xa5, back = 0xa5;
	unsigned int i;

	for(i = 0; i < sizeof(key); i++) {
		key[i] = (uint8_t)i;
		nonce[i] = (uint8_t)i;
	}
	if(mp_crypto_isap_aead_encrypt(key, sizeof(key), nonce, sizeof(nonce), NULL, 0, NULL, 0, NULL, tag, sizeof(tag)) != TRUE ||
		mp_crypto_selftest_equal(tag, expected, sizeof(expected)) != YES)
		return(NO);
	if(mp_crypto_isap_aead_encrypt(key, sizeof(key), nonce, sizeof(nonce), NULL, 0, &pt, 1, &ct, tag, sizeof(tag)) != TRUE ||
		ct != 0x2c ||
		mp_crypto_isap_aead_decrypt(key, sizeof(key), nonce, sizeof(nonce), NULL, 0, &ct, 1, tag, sizeof(tag), &back) != TRUE ||
		back != pt)
		return(NO);
	tag[0] ^= 1;
	back = 0xa5;
	if(mp_crypto_isap_aead_decrypt(key, sizeof(key), nonce, sizeof(nonce), NULL, 0, &ct, 1, tag, sizeof(tag), &back) != FALSE ||
		back != 0xa5)
		return(NO);
	return(YES);
}

#endif
