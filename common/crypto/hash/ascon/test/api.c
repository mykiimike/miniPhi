/* Host checks of the generic hash and firmware self-test integrations. */
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_ASCON
#define SUPPORT_COMMON_CRYPTO_PERMUTATION_ASCON
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_KDF_HKDF
#define SUPPORT_COMMON_CRYPTO_RNG_HMAC_DRBG
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_SELFTEST_ASCON_HASH
#include <mp.h>
#include <crypto/asconp.h>
#include <crypto/ascon_hash.h>
#include <crypto/hash.h>
#include <crypto/hkdf.h>
#include <crypto/hmac.h>
#include <crypto/hmac_drbg.h>
#include <crypto/selftest.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../permutation/ascon/asconp.c"
#include "../ascon_hash.c"
#include "../../index.c"
#include "../../../mac/hmac/hmac.c"
#include "../../../kdf/hkdf/hkdf.c"
#include "../../../rng/hmac_drbg/hmac_drbg.c"
#include "../../../selftest/hash/ascon.c"

static int fail(const char *what) {
	fprintf(stderr, "ascon hash dispatch: %s\n", what);
	return(1);
}

int main(void) {
	mp_crypto_hash_t ctx;
	mp_crypto_hmac_t mac;
	mp_crypto_hmac_drbg_t drbg;
	uint8_t got[MP_CRYPTO_ASCON_HASH256_LEN], expected[MP_CRYPTO_ASCON_HASH256_LEN];
	const char *const name = "Ascon-Hash256";

	if(mp_crypto_selftest_ascon_hash() != YES || mp_crypto_ascon_hash256("Hello", 5, expected) != TRUE ||
		mp_crypto_hash_init(&ctx, name) != TRUE || mp_crypto_hash_size(&ctx) != sizeof(got))
		return(fail("self-test or init"));
	mp_crypto_hash_update(&ctx, "Hel", 3);
	mp_crypto_hash_update(&ctx, "lo", 2);
	if(mp_crypto_hash_digest(&ctx, got) != sizeof(got) || memcmp(got, expected, sizeof(got)) != 0)
		return(fail("digest"));
	if(mp_crypto_hash_init(&ctx, "ascon_hash") != TRUE)
		return(fail("module name"));
	mp_crypto_hash_update(&ctx, "Hel", 3);
	mp_crypto_hash_update(&ctx, NULL, 1);
	if(mp_crypto_hash_digest(&ctx, got) || memcmp(got, expected, sizeof(got)) != 0)
		return(fail("digest after rejected input"));

	/* A 32-byte digest does not fit the 8-byte sponge rate. Do not silently
	 * layer HMAC or HMAC-DRBG over it through the generic hash selector. */
	if(mp_crypto_hmac_init(&mac, name, got, sizeof(got)) != FALSE ||
		mp_crypto_hmac_drbg_init(&drbg, name, got, sizeof(got), expected, sizeof(expected), NULL, 0) != FALSE)
		return(fail("unsupported HMAC construction accepted"));
	if(mp_crypto_hkdf_extract(name, NULL, 0, expected, sizeof(expected), got) != 0 ||
		mp_crypto_hkdf_expand(name, expected, sizeof(expected), NULL, 0, got, sizeof(got)) != 0 ||
		mp_crypto_hkdf(name, NULL, 0, expected, sizeof(expected), NULL, 0, got, sizeof(got)) != 0 ||
		memcmp(got, expected, sizeof(got)) != 0)
		return(fail("HKDF accepted unsupported hash or wrote output"));
	return(0);
}
