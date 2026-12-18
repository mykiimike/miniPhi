/* miniPhi - RTOS, GPL-3.0-or-later */
#include <mp.h>

#if defined(MP_CRYPTO_SELFTEST_ASCON_AEAD) && defined(SUPPORT_COMMON_CRYPTO_MODE_ASCON)

#include <crypto/ascon_aead.h>
#include <crypto/selftest.h>

mp_bool_t mp_crypto_selftest_ascon_aead(void) {
	/* Ascon-AEAD128, SP 800-232 known-answer count 34. */
	static const uint8_t expected[MP_CRYPTO_ASCON_AEAD128_TAG] = {
		0xdd, 0x57, 0x6a, 0xba, 0x1c, 0xd3, 0xe6, 0xfc, 0x70, 0x4d, 0xe0, 0x2a, 0xed, 0xb7, 0x95, 0x88,
	};
	uint8_t key[MP_CRYPTO_ASCON_AEAD128_KEY], nonce[MP_CRYPTO_ASCON_AEAD128_NONCE], tag[MP_CRYPTO_ASCON_AEAD128_TAG];
	uint8_t pt = 0x20, ct, back = 0xa5;
	unsigned int i;

	for(i = 0; i < sizeof(key); i++)
		key[i] = (uint8_t)i;
	for(i = 0; i < sizeof(nonce); i++)
		nonce[i] = (uint8_t)(0x10u + i);
	if(mp_crypto_ascon_aead128_encrypt(key, sizeof(key), nonce, sizeof(nonce), NULL, 0, &pt, 1, &ct, tag, sizeof(tag)) != TRUE ||
		ct != 0xe8 || mp_crypto_selftest_equal(tag, expected, sizeof(expected)) != YES ||
		mp_crypto_ascon_aead128_decrypt(key, sizeof(key), nonce, sizeof(nonce), NULL, 0, &ct, 1, tag, sizeof(tag), &back) != TRUE ||
		back != pt)
		return(NO);
	tag[0] ^= 1;
	back = 0xa5;
	if(mp_crypto_ascon_aead128_decrypt(key, sizeof(key), nonce, sizeof(nonce), NULL, 0, &ct, 1, tag, sizeof(tag), &back) != FALSE ||
		back != 0xa5)
		return(NO);
	return(YES);
}

#endif
