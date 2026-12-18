/* miniPhi - RTOS, GPL-3.0-or-later */
#include <mp.h>

#if defined(MP_CRYPTO_SELFTEST_SIPHASH) && defined(SUPPORT_COMMON_CRYPTO_MAC_SIPHASH)

#include <crypto/selftest.h>
#include <crypto/siphash.h>

mp_bool_t mp_crypto_selftest_siphash(void) {
	/* Aumasson and Bernstein's SipHash-2-4 vector for length zero. */
	static const uint8_t key[MP_CRYPTO_SIPHASH_KEY] = {
		0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
		0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
	};
	static const uint8_t expected[MP_CRYPTO_SIPHASH_SIZE] = {
		0x31, 0x0e, 0x0e, 0xdd, 0x47, 0xdb, 0x6f, 0x72,
	};
	uint8_t tag[MP_CRYPTO_SIPHASH_SIZE];

	if(mp_crypto_siphash(key, sizeof(key), NULL, 0, tag) != TRUE)
		return(NO);
	return(mp_crypto_selftest_equal(tag, expected, sizeof(expected)));
}

#endif
