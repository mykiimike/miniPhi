/* miniPhi - GPL-3.0-or-later */
#include <mp.h>

#if defined(MP_CRYPTO_SELFTEST_BLAKE3) && defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE3)

/* Official BLAKE3 vector for 1025 bytes of i % 251, truncated to 32 bytes.
 * The last byte forces the first full chunk through the parent tree. */
static const uint8_t _blake3_expected[MP_CRYPTO_BLAKE3_OUT] = {
	0xd0, 0x02, 0x78, 0xae, 0x47, 0xeb, 0x27, 0xb3, 0x4f, 0xae, 0xcf, 0x67, 0xb4, 0xfe, 0x26, 0x3f,
	0x82, 0xd5, 0x41, 0x29, 0x16, 0xc1, 0xff, 0xd9, 0x7c, 0x8c, 0xb7, 0xfb, 0x81, 0x4b, 0x84, 0x44,
};

/* Reserved only when the self-test is enabled; never on the task stack. */
static mp_crypto_blake3_t _blake3_selftest_ctx;

mp_bool_t mp_crypto_selftest_blake3(void) {
	mp_crypto_lock_t lock = mp_crypto_lock();
	uint8_t block[MP_CRYPTO_BLAKE3_BLOCK], digest[MP_CRYPTO_BLAKE3_OUT];
	mp_bool_t ok = NO;
	unsigned int base, v = 0;
	uint8_t last;

	if(mp_crypto_blake3_init(&_blake3_selftest_ctx) != TRUE)
		goto done;
	for(base = 0; base < MP_CRYPTO_BLAKE3_CHUNK; base += sizeof(block)) {
		unsigned int j;

		for(j = 0; j < sizeof(block); j++) {
			block[j] = (uint8_t)v++;
			if(v == 251u)
				v = 0;
		}
		if(mp_crypto_blake3_update(&_blake3_selftest_ctx, block, sizeof(block)) != TRUE)
			goto done;
	}
	last = (uint8_t)v;
	if(mp_crypto_blake3_update(&_blake3_selftest_ctx, &last, 1) == TRUE &&
		mp_crypto_blake3_final(&_blake3_selftest_ctx, digest, sizeof(digest)) == TRUE)
		ok = mp_crypto_selftest_equal(digest, _blake3_expected, sizeof(digest));

done:
	mp_crypto_wipe(&_blake3_selftest_ctx, sizeof(_blake3_selftest_ctx));
	mp_crypto_unlock(lock);
	return(ok);
}

#endif
