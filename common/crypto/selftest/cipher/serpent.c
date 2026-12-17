/* miniPhi - RTOS, GPL-3.0-or-later */
#include <mp.h>

#if defined(MP_CRYPTO_SELFTEST_SERPENT) && defined(SUPPORT_COMMON_CRYPTO_CIPHER_SERPENT)

#include <crypto/selftest.h>
#include <crypto/serpent.h>

mp_bool_t mp_crypto_selftest_serpent(void) {
	/* AES submission ecb_vk.txt, set key 8000..00, plaintext 0000..00.
	 * Byte 0 is the most significant byte. */
	uint8_t key[32];
	uint8_t pt[MP_CRYPTO_SERPENT_BLOCK];
	uint8_t out[MP_CRYPTO_SERPENT_BLOCK];
	static const uint8_t expected[MP_CRYPTO_SERPENT_BLOCK] = {
#if MP_CRYPTO_SERPENT_BITS == 128
		0x49, 0xaf, 0xbf, 0xad, 0x9d, 0x5a, 0x34, 0x05, 0x2c, 0xd8, 0xff, 0xa5, 0x98, 0x6b, 0xd2, 0xdd,
#elif MP_CRYPTO_SERPENT_BITS == 192
		0xe7, 0x8e, 0x54, 0x02, 0xc7, 0x19, 0x55, 0x68, 0xac, 0x36, 0x78, 0xf7, 0xa3, 0xf6, 0x0c, 0x66,
#else
		0xab, 0xed, 0x96, 0xe7, 0x66, 0xbf, 0x28, 0xcb, 0xc0, 0xeb, 0xd2, 0x1a, 0x82, 0xef, 0x08, 0x19,
#endif
	};
	mp_crypto_serpent_t ctx;
	mp_bool_t ok = NO;
	unsigned int i;

	for(i = 0u; i < sizeof(key); i++)
		key[i] = 0u;
	key[0] = 0x80u;
	for(i = 0u; i < sizeof(pt); i++)
		pt[i] = 0u;
	if(mp_crypto_serpent_init(&ctx, key, MP_CRYPTO_SERPENT_KEY) != TRUE)
		return(NO);
	if(mp_crypto_serpent_update_block(&ctx, pt, sizeof(pt), out) == sizeof(out) &&
		mp_crypto_selftest_equal(out, expected, sizeof(expected)) == YES &&
		mp_crypto_serpent_update_block_inv(&ctx, expected, sizeof(expected), out) == sizeof(out))
		ok = mp_crypto_selftest_equal(out, pt, sizeof(pt));
	mp_crypto_serpent_free(&ctx);
	mp_crypto_wipe(key, sizeof(key));
	return(ok);
}

#endif
