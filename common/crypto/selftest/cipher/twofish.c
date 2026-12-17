/* miniPhi - RTOS, GPL-3.0-or-later */
#include <mp.h>

#if defined(MP_CRYPTO_SELFTEST_TWOFISH) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_TWOFISH)

#include <crypto/selftest.h>
#include <crypto/twofish.h>

mp_bool_t mp_crypto_selftest_twofish(void) {
	/* Twofish AES submission, ecb_tbl.txt I=1: zero key, zero plaintext.
	 * https://www.schneier.com/wp-content/uploads/2015/12/ecb_ival.txt */
	static const uint8_t key[32] = { 0 };
	static const uint8_t pt[MP_CRYPTO_TWOFISH_BLOCK] = { 0 };
	static const uint8_t expected[MP_CRYPTO_TWOFISH_BLOCK] = {
	#if MP_CRYPTO_TWOFISH_BITS == 128
		0x9f, 0x58, 0x9f, 0x5c, 0xf6, 0x12, 0x2c, 0x32, 0xb6, 0xbf, 0xec, 0x2f, 0x2a, 0xe8, 0xc3, 0x5a,
	#elif MP_CRYPTO_TWOFISH_BITS == 192
		0xef, 0xa7, 0x1f, 0x78, 0x89, 0x65, 0xbd, 0x44, 0x53, 0xf8, 0x60, 0x17, 0x8f, 0xc1, 0x91, 0x01,
	#else
		0x57, 0xff, 0x73, 0x9d, 0x4d, 0xc9, 0x2c, 0x1b, 0xd7, 0xfc, 0x01, 0x70, 0x0c, 0xc8, 0x21, 0x6f,
	#endif
	};
	mp_crypto_twofish_t ctx;
	uint8_t out[MP_CRYPTO_TWOFISH_BLOCK];
	mp_bool_t ok = NO;

	if(mp_crypto_twofish_init(&ctx, key, MP_CRYPTO_TWOFISH_KEY) != TRUE)
		return(NO);
	if(mp_crypto_twofish_update_block(&ctx, pt, sizeof(out), out) == sizeof(out) &&
		mp_crypto_selftest_equal(out, expected, sizeof(expected)) == YES &&
		mp_crypto_twofish_update_block_inv(&ctx, expected, sizeof(expected), out) == sizeof(out))
		ok = mp_crypto_selftest_equal(out, pt, sizeof(pt));
	mp_crypto_twofish_free(&ctx);
	return(ok);
}

#endif
