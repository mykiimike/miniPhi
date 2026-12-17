/* miniPhi - RTOS, GPL-3.0-or-later */
#include <mp.h>

#if defined(MP_CRYPTO_SELFTEST_SM4) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_SM4)

#include <crypto/selftest.h>
#include <crypto/sm4.h>

mp_bool_t mp_crypto_selftest_sm4(void) {
	/* GB/T 32907 single-block vector: the key also serves as the input. */
	static const uint8_t input[MP_CRYPTO_SM4_KEY] = {
		0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef, 0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10,
	};
	static const uint8_t expected[MP_CRYPTO_SM4_BLOCK] = {
		0x68, 0x1e, 0xdf, 0x34, 0xd2, 0x06, 0x96, 0x5e, 0x86, 0xb3, 0xe9, 0x4f, 0x53, 0x6e, 0x42, 0x46,
	};
	mp_crypto_sm4_t ctx;
	uint8_t out[MP_CRYPTO_SM4_BLOCK];
	mp_bool_t ok = NO;

	if(mp_crypto_sm4_init(&ctx, input, sizeof(input)) != TRUE)
		return(NO);
	if(mp_crypto_sm4_update_block(&ctx, input, sizeof(input), out) == sizeof(out) &&
		mp_crypto_selftest_equal(out, expected, sizeof(expected)) == YES &&
		mp_crypto_sm4_update_block_inv(&ctx, expected, sizeof(expected), out) == sizeof(out))
		ok = mp_crypto_selftest_equal(out, input, sizeof(input));
	mp_crypto_sm4_free(&ctx);
	return(ok);
}

#endif
