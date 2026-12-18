/* Host vectors for AES-CMAC. Not linked into the firmware.
 * The first include of the implementation is what ctlint compiles.
 * Vectors: RFC 4493 (AES-128) and NIST SP 800-38B examples (AES-192, AES-256).
 */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER_AES
#define MP_CRYPTO_AES_BITS 128
#define SUPPORT_COMMON_CRYPTO_MAC
#define SUPPORT_COMMON_CRYPTO_MAC_CMAC
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/aes.h>
#include <crypto/cmac.h>
#include <crypto/mac.h>
#include "vectors.h"

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../cipher/aes/aes.c"
#include "../cmac.c"
#include "../../index.c"

static int fail(const char *what) {
	fprintf(stderr, "cmac %s\n", what);
	return(1);
}

static int tag_fail(const char *what, const uint8_t *got) {
	unsigned int i;

	fprintf(stderr, "cmac %s ", what);
	for(i = 0; i < 16u; i++)
		fprintf(stderr, "%02x", got[i]);
	fprintf(stderr, "\n");
	return(1);
}

static int shot(const uint8_t *key, unsigned int keylen, const uint8_t *msg, unsigned int n, uint8_t tag[16]) {
	return(mp_crypto_cmac(key, keylen, msg, n, tag) == 16u);
}

static int stream_at(const uint8_t *key, unsigned int keylen, const uint8_t *msg, unsigned int n, unsigned int cut, uint8_t tag[16]) {
	mp_crypto_cmac_t ctx;

	if(cut > n)
		return(0);
	if(mp_crypto_cmac_init(&ctx, key, keylen) != TRUE)
		return(0);
	mp_crypto_cmac_update(&ctx, msg, cut);
	mp_crypto_cmac_update(&ctx, NULL, 0);
	mp_crypto_cmac_update(&ctx, msg + cut, n - cut);
	return(mp_crypto_cmac_final(&ctx, tag) == 16u);
}

static int expect_msg(const char *what, const uint8_t *key, unsigned int keylen, const uint8_t *msg, unsigned int n, const uint8_t ref[16]) {
	uint8_t tag[16];

	if(!shot(key, keylen, n ? msg : NULL, n, tag) || memcmp(tag, ref, 16) != 0)
		return(tag_fail(what, tag));
	if(!stream_at(key, keylen, msg, n, 0, tag) || memcmp(tag, ref, 16) != 0)
		return(tag_fail(what, tag));
	if(!stream_at(key, keylen, msg, n, n, tag) || memcmp(tag, ref, 16) != 0)
		return(tag_fail(what, tag));
	if(n > 0 && (!stream_at(key, keylen, msg, n, 1, tag) || memcmp(tag, ref, 16) != 0))
		return(tag_fail(what, tag));
	if(n >= 16u && (!stream_at(key, keylen, msg, n, 16, tag) || memcmp(tag, ref, 16) != 0))
		return(tag_fail(what, tag));
	return(0);
}

static int vectors(void) {
	if(expect_msg("128 empty", cmac_k128, 16, cmac_msg, 0, cmac_t128_0))
		return(1);
	if(expect_msg("128 full", cmac_k128, 16, cmac_msg, 16, cmac_t128_16))
		return(1);
	if(expect_msg("128 partial", cmac_k128, 16, cmac_msg, 40, cmac_t128_40))
		return(1);
	if(expect_msg("128 multi", cmac_k128, 16, cmac_msg, 64, cmac_t128_64))
		return(1);
	if(expect_msg("192 empty", cmac_k192, 24, cmac_msg, 0, cmac_t192_0))
		return(1);
	if(expect_msg("192 full", cmac_k192, 24, cmac_msg, 16, cmac_t192_16))
		return(1);
	if(expect_msg("192 partial", cmac_k192, 24, cmac_msg, 40, cmac_t192_40))
		return(1);
	if(expect_msg("192 multi", cmac_k192, 24, cmac_msg, 64, cmac_t192_64))
		return(1);
	if(expect_msg("256 empty", cmac_k256, 32, cmac_msg, 0, cmac_t256_0))
		return(1);
	if(expect_msg("256 full", cmac_k256, 32, cmac_msg, 16, cmac_t256_16))
		return(1);
	if(expect_msg("256 partial", cmac_k256, 32, cmac_msg, 40, cmac_t256_40))
		return(1);
	if(expect_msg("256 multi", cmac_k256, 32, cmac_msg, 64, cmac_t256_64))
		return(1);
	return(0);
}

static int failures(void) {
	mp_crypto_cmac_t ctx;
	uint8_t tag[16];

	if(mp_crypto_cmac_init(NULL, cmac_k128, 16) != FALSE)
		return(fail("null ctx"));
	if(mp_crypto_cmac_init(&ctx, NULL, 16) != FALSE)
		return(fail("null key"));
	if(mp_crypto_cmac_init(&ctx, cmac_k128, 0) != FALSE)
		return(fail("key 0"));
	if(mp_crypto_cmac_init(&ctx, cmac_k128, 15) != FALSE)
		return(fail("key 15"));
	if(mp_crypto_cmac_init(&ctx, cmac_k128, 17) != FALSE)
		return(fail("key 17"));
	if(mp_crypto_cmac_init(&ctx, cmac_k192, 23) != FALSE)
		return(fail("key 23"));
	if(mp_crypto_cmac_init(&ctx, cmac_k256, 31) != FALSE)
		return(fail("key 31"));
	if(mp_crypto_cmac_init(&ctx, cmac_k256, 33) != FALSE)
		return(fail("key 33"));
	memset(tag, 0xa5, sizeof(tag));
	if(mp_crypto_cmac_final(&ctx, tag) != 0 || tag[0] != 0xa5)
		return(fail("final dead"));
	if(mp_crypto_cmac_init(&ctx, cmac_k128, 16) != TRUE)
		return(fail("init"));
	mp_crypto_cmac_update(&ctx, NULL, 1);
	memset(tag, 0xa5, sizeof(tag));
	if(mp_crypto_cmac_final(&ctx, tag) != 0 || tag[0] != 0xa5)
		return(fail("null data"));
	if(mp_crypto_cmac_init(&ctx, cmac_k128, 16) != TRUE)
		return(fail("init overlap"));
	if(mp_crypto_cmac_final(&ctx, (uint8_t *)&ctx) != 0 || !ctx.live)
		return(fail("tag overlap"));
	mp_crypto_cmac_free(&ctx);
	memset(tag, 0xa5, sizeof(tag));
	if(mp_crypto_cmac(cmac_k128, 15, cmac_msg, 16, tag) != 0 || tag[0] != 0xa5)
		return(fail("shot len"));
	if(mp_crypto_cmac(cmac_k128, 16, NULL, 1, tag) != 0 || tag[0] != 0xa5)
		return(fail("shot data"));
	if(mp_crypto_cmac(cmac_k128, 16, cmac_msg, 0, NULL) != 0)
		return(fail("shot tag"));
	return(0);
}

static int dispatch(void) {
	mp_crypto_mac_t mac;
	uint8_t tag[16];

	if(mp_crypto_mac_init(&mac, "CMAC", cmac_k128, 16) != TRUE || mp_crypto_mac_size(&mac) != 16u)
		return(fail("dispatch init"));
	mp_crypto_mac_update(&mac, cmac_msg, 16);
	if(mp_crypto_mac_final(&mac, tag) != 16u || memcmp(tag, cmac_t128_16, 16) != 0)
		return(tag_fail("dispatch", tag));
	if(mp_crypto_mac_init(&mac, "cmac", cmac_k128, 16) != TRUE)
		return(fail("dispatch case"));
	mp_crypto_mac_update(&mac, NULL, 0);
	if(mp_crypto_mac_final(&mac, tag) != 16u || memcmp(tag, cmac_t128_0, 16) != 0)
		return(tag_fail("dispatch empty", tag));
	if(mp_crypto_mac_init(&mac, "CMAC", cmac_k128, 15) != FALSE)
		return(fail("dispatch key"));
	if(mp_crypto_mac_init(&mac, "AES-CMAC", cmac_k128, 16) != FALSE)
		return(fail("dispatch other name"));
	return(0);
}

#ifdef MP_CRYPTO_SCA
static int entropy(void) {
	mp_crypto_cmac_t ctx;
	mp_crypto_mac_t mac;
	uint8_t tag[16];

	memset(tag, 0xa5, sizeof(tag));
	test_mask_entropy_fail = 1;
	if(mp_crypto_cmac_init(&ctx, cmac_k128, 16) != FALSE)
		return(fail("entropy init"));
	if(mp_crypto_cmac(cmac_k128, 16, cmac_msg, 16, tag) != 0 || tag[0] != 0xa5)
		return(fail("entropy shot"));
	if(mp_crypto_mac_init(&mac, "CMAC", cmac_k128, 16) != FALSE)
		return(fail("entropy dispatch"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_cmac_init(&ctx, cmac_k128, 16) != TRUE)
		return(fail("entropy recover"));
	test_mask_entropy_fail = 1;
	mp_crypto_cmac_update(&ctx, cmac_msg, 16);
	memset(tag, 0xa5, sizeof(tag));
	if(mp_crypto_cmac_final(&ctx, tag) != 0 || tag[0] != 0xa5)
		return(fail("entropy update"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_cmac_init(&ctx, cmac_k128, 16) != TRUE)
		return(fail("entropy final init"));
	mp_crypto_cmac_update(&ctx, cmac_msg, 16);
	test_mask_entropy_fail = 1;
	memset(tag, 0xa5, sizeof(tag));
	if(mp_crypto_cmac_final(&ctx, tag) != 0 || tag[0] != 0xa5)
		return(fail("entropy final"));
	test_mask_entropy_fail = 0;
	return(0);
}
#endif

int main(void) {
	if(vectors())
		return(1);
	if(failures())
		return(1);
	if(dispatch())
		return(1);
#ifdef MP_CRYPTO_SCA
	if(entropy())
		return(1);
#endif
	return(0);
}
