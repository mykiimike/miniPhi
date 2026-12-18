/* miniPhi - RTOS, GPL-3.0-or-later */
#include <mp.h>

#if defined(MP_CRYPTO_SELFTEST_ASCON_HASH) && defined(SUPPORT_COMMON_CRYPTO_HASH_ASCON)

#include <crypto/ascon_hash.h>
#include <crypto/selftest.h>

mp_bool_t mp_crypto_selftest_ascon_hash(void) {
	static const uint8_t expected[MP_CRYPTO_ASCON_HASH256_LEN] = {
		0xc1, 0xbe, 0xeb, 0xe1, 0x25, 0x1d, 0x56, 0x2c, 0x45, 0x26, 0xd6, 0xb9, 0x47, 0xce, 0xfb, 0x93,
		0x29, 0x98, 0x49, 0x94, 0x24, 0xf6, 0xcd, 0x18, 0x6e, 0x76, 0x4a, 0xa0, 0xa3, 0x6c, 0xdd, 0xb7,
	};
	uint8_t digest[MP_CRYPTO_ASCON_HASH256_LEN];

	if(mp_crypto_ascon_hash256("Hello", 5, digest) != TRUE)
		return(NO);
	return(mp_crypto_selftest_equal(digest, expected, sizeof(expected)));
}

#endif
