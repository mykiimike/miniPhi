/* miniPhi - RTOS, GPL-3.0-or-later */
#include <mp.h>

#if defined(MP_CRYPTO_SELFTEST_DECAF448) && defined(SUPPORT_COMMON_CRYPTO_ECC_DECAF448)

#include <crypto/decaf448.h>
#include <crypto/selftest.h>
#include <string.h>

mp_bool_t mp_crypto_selftest_decaf448(void) {
	/* RFC 9496: encoding of the canonical generator. */
	static const uint8_t gen[MP_CRYPTO_DECAF448_BYTES] = {
		0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66,
		0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x33, 0x33, 0x33, 0x33,
		0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33,
		0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33,
	};
	mp_crypto_decaf448_t p;
	uint8_t out[MP_CRYPTO_DECAF448_BYTES], bad[MP_CRYPTO_DECAF448_BYTES];

	if(mp_crypto_decaf448_decode(&p, gen) != TRUE)
		return(NO);
	mp_crypto_decaf448_encode(out, &p);
	if(!mp_crypto_selftest_equal(out, gen, sizeof(gen)))
		return(NO);
	memcpy(bad, gen, sizeof(bad));
	bad[0] ^= 1;
	if(mp_crypto_decaf448_decode(&p, bad) != FALSE)
		return(NO);
	return(YES);
}

#endif
