/* miniPhi - RTOS, GPL-3.0-or-later */
#include <mp.h>

#if defined(MP_CRYPTO_SELFTEST_BLS12_381) && defined(SUPPORT_COMMON_CRYPTO_ECC_BLS12_381)

#include <crypto/bls12_381.h>
#include <crypto/selftest.h>
#include <string.h>

mp_bool_t mp_crypto_selftest_bls12_381(void) {
	/* Zcash / CFRG compressed G1 generator. */
	static const uint8_t gen[MP_CRYPTO_BLS12_381_G1_COMPRESSED] = {
		0x97, 0xf1, 0xd3, 0xa7, 0x31, 0x97, 0xd7, 0x94, 0x26, 0x95, 0x63, 0x8c, 0x4f, 0xa9, 0xac, 0x0f,
		0xc3, 0x68, 0x8c, 0x4f, 0x97, 0x74, 0xb9, 0x05, 0xa1, 0x4e, 0x3a, 0x3f, 0x17, 0x1b, 0xac, 0x58,
		0x6c, 0x55, 0xe8, 0x3f, 0xf9, 0x7a, 0x1a, 0xef, 0xfb, 0x3a, 0xf0, 0x0a, 0xdb, 0x22, 0xc6, 0xbb,
	};
	uint8_t out[MP_CRYPTO_BLS12_381_G1_COMPRESSED], bad[MP_CRYPTO_BLS12_381_G1_COMPRESSED];
	mp_bool_t inf;

	mp_crypto_bls12_381_g1_generator(out);
	if(!mp_crypto_selftest_equal(out, gen, sizeof(gen)))
		return(NO);
	if(mp_crypto_bls12_381_g1_decode(gen, sizeof(gen), NULL, NULL, &inf) != YES || inf != NO)
		return(NO);
	memcpy(bad, gen, sizeof(bad));
	bad[0] = 0x1f;
	bad[1] = 0xff;
	if(mp_crypto_bls12_381_g1_decode(bad, sizeof(bad), NULL, NULL, NULL) != NO)
		return(NO);
	return(YES);
}

#endif
