/* miniPhi - RTOS, GPL-3.0-or-later */
#include <mp.h>

#if defined(MP_CRYPTO_SELFTEST_SM3) && defined(SUPPORT_COMMON_CRYPTO_HASH_SM3)

#include <crypto/selftest.h>
#include <crypto/sm3.h>

mp_bool_t mp_crypto_selftest_sm3(void) {
	/* GM/T 0004, example 1. */
	static const uint8_t expected[MP_CRYPTO_SM3_SIZE] = {
		0x66, 0xc7, 0xf0, 0xf4, 0x62, 0xee, 0xed, 0xd9, 0xd1, 0xf2, 0xd4, 0x6b, 0xdc, 0x10, 0xe4, 0xe2,
		0x41, 0x67, 0xc4, 0x87, 0x5c, 0xf2, 0xf7, 0xa2, 0x29, 0x7d, 0xa0, 0x2b, 0x8f, 0x4b, 0xa8, 0xe0,
	};
	uint8_t digest[MP_CRYPTO_SM3_SIZE];

	if(mp_crypto_sm3("abc", 3, digest) != TRUE)
		return(NO);
	return(mp_crypto_selftest_equal(digest, expected, sizeof(expected)));
}

#endif
