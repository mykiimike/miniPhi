/* Host vectors for NIST SP 800-185 KMAC. Not linked into the firmware.
 * The first include of the implementation is what ctlint compiles.
 */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_MAC
#define SUPPORT_COMMON_CRYPTO_MAC_KMAC
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/kmac.h>
#include <crypto/mac.h>
#include "vectors.h"

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../hash/shake/shake.c"
#include "../kmac.c"
#include "../../index.c"

static int fail(const char *what) {
	fprintf(stderr, "kmac %s\n", what);
	return(1);
}

static int tag_fail(const char *what, const uint8_t *got, unsigned int n) {
	unsigned int i;

	fprintf(stderr, "kmac %s ", what);
	for(i = 0; i < n; i++)
		fprintf(stderr, "%02x", got[i]);
	fprintf(stderr, "\n");
	return(1);
}

static void fill_msg200(uint8_t *m) {
	unsigned int i;

	for(i = 0; i < 200u; i++)
		m[i] = (uint8_t)i;
}

static int shot128(const uint8_t *msg, unsigned int n, const uint8_t *S, unsigned int slen, uint8_t *tag, unsigned int taglen) {
	return(mp_crypto_kmac128(kmac_key, 32, n ? msg : NULL, n, slen ? S : NULL, slen, tag, taglen) == taglen);
}

static int shot256(const uint8_t *msg, unsigned int n, const uint8_t *S, unsigned int slen, uint8_t *tag, unsigned int taglen) {
	return(mp_crypto_kmac256(kmac_key, 32, n ? msg : NULL, n, slen ? S : NULL, slen, tag, taglen) == taglen);
}

static int stream128(const uint8_t *msg, unsigned int n, unsigned int cut, const uint8_t *S, unsigned int slen, uint8_t *tag, unsigned int taglen) {
	mp_crypto_kmac_t ctx;

	if(cut > n)
		return(0);
	if(mp_crypto_kmac128_init(&ctx, kmac_key, 32, slen ? S : NULL, slen) != TRUE)
		return(0);
	mp_crypto_kmac_update(&ctx, msg, cut);
	mp_crypto_kmac_update(&ctx, NULL, 0);
	mp_crypto_kmac_update(&ctx, msg + cut, n - cut);
	return(mp_crypto_kmac_final(&ctx, tag, taglen) == taglen);
}

static int expect128(const char *what, const uint8_t *msg, unsigned int n, const uint8_t *S, unsigned int slen, const uint8_t *ref, unsigned int taglen) {
	uint8_t tag[64];

	if(!shot128(msg, n, S, slen, tag, taglen) || memcmp(tag, ref, taglen) != 0)
		return(tag_fail(what, tag, taglen));
	if(!stream128(msg, n, 0, S, slen, tag, taglen) || memcmp(tag, ref, taglen) != 0)
		return(tag_fail(what, tag, taglen));
	if(!stream128(msg, n, n, S, slen, tag, taglen) || memcmp(tag, ref, taglen) != 0)
		return(tag_fail(what, tag, taglen));
	if(n > 0 && (!stream128(msg, n, 1, S, slen, tag, taglen) || memcmp(tag, ref, taglen) != 0))
		return(tag_fail(what, tag, taglen));
	return(0);
}

static int vectors(void) {
	uint8_t msg200[200];
	uint8_t tag[64];

	fill_msg200(msg200);
	if(expect128("sample1", kmac_msg4, 4, NULL, 0, kmac128_1, 32))
		return(1);
	if(expect128("sample2", kmac_msg4, 4, kmac_S, 21, kmac128_2, 32))
		return(1);
	if(expect128("sample3", msg200, 200, kmac_S, 21, kmac128_3, 32))
		return(1);
	if(!shot256(kmac_msg4, 4, kmac_S, 21, tag, 64) || memcmp(tag, kmac256_4, 64) != 0)
		return(tag_fail("sample4", tag, 64));
	if(!shot256(msg200, 200, NULL, 0, tag, 64) || memcmp(tag, kmac256_5, 64) != 0)
		return(tag_fail("sample5", tag, 64));
	if(!shot256(msg200, 200, kmac_S, 21, tag, 64) || memcmp(tag, kmac256_6, 64) != 0)
		return(tag_fail("sample6", tag, 64));
	if(mp_crypto_kmacxof128(kmac_key, 32, kmac_msg4, 4, NULL, 0, tag, 32) != 32u || memcmp(tag, kmacxof128_1, 32) != 0)
		return(tag_fail("xof128-1", tag, 32));
	if(mp_crypto_kmacxof128(kmac_key, 32, kmac_msg4, 4, kmac_S, 21, tag, 32) != 32u || memcmp(tag, kmacxof128_2, 32) != 0)
		return(tag_fail("xof128-2", tag, 32));
	if(mp_crypto_kmacxof128(kmac_key, 32, msg200, 200, kmac_S, 21, tag, 32) != 32u || memcmp(tag, kmacxof128_3, 32) != 0)
		return(tag_fail("xof128-3", tag, 32));
	if(mp_crypto_kmacxof256(kmac_key, 32, kmac_msg4, 4, kmac_S, 21, tag, 64) != 64u || memcmp(tag, kmacxof256_4, 64) != 0)
		return(tag_fail("xof256-4", tag, 64));
	if(mp_crypto_kmacxof256(kmac_key, 32, msg200, 200, NULL, 0, tag, 64) != 64u || memcmp(tag, kmacxof256_5, 64) != 0)
		return(tag_fail("xof256-5", tag, 64));
	if(mp_crypto_kmacxof256(kmac_key, 32, msg200, 200, kmac_S, 21, tag, 64) != 64u || memcmp(tag, kmacxof256_6, 64) != 0)
		return(tag_fail("xof256-6", tag, 64));
	return(0);
}

static int failures(void) {
	mp_crypto_kmac_t ctx;
	uint8_t tag[32];

	if(mp_crypto_kmac128_init(NULL, kmac_key, 32, NULL, 0) != FALSE)
		return(fail("null ctx"));
	if(mp_crypto_kmac128_init(&ctx, NULL, 32, NULL, 0) != FALSE)
		return(fail("null key"));
	if(mp_crypto_kmac128_init(&ctx, kmac_key, 0, NULL, 0) != FALSE)
		return(fail("key 0"));
	if(mp_crypto_kmac128_init(&ctx, kmac_key, 32, NULL, 1) != FALSE)
		return(fail("null S"));
	if(mp_crypto_kmac128_init(&ctx, kmac_key, 32, NULL, 0) != TRUE)
		return(fail("empty S"));
	mp_crypto_kmac_free(&ctx);
	memset(tag, 0xa5, sizeof(tag));
	if(mp_crypto_kmac_final(&ctx, tag, 32) != 0 || tag[0] != 0xa5)
		return(fail("final dead"));
	if(mp_crypto_kmac128_init(&ctx, kmac_key, 32, NULL, 0) != TRUE)
		return(fail("init"));
	mp_crypto_kmac_update(&ctx, NULL, 1);
	memset(tag, 0xa5, sizeof(tag));
	if(mp_crypto_kmac_final(&ctx, tag, 32) != 0 || tag[0] != 0xa5)
		return(fail("null data"));
	if(mp_crypto_kmac128_init(&ctx, kmac_key, 32, NULL, 0) != TRUE)
		return(fail("init overlap"));
	if(mp_crypto_kmac_final(&ctx, (uint8_t *)&ctx, 32) != 0 || !ctx.live)
		return(fail("tag overlap"));
	memset(tag, 0xa5, sizeof(tag));
	if(mp_crypto_kmac_final(&ctx, tag, 0) != 0 || tag[0] != 0xa5 || !ctx.live)
		return(fail("taglen 0"));
	mp_crypto_kmac_free(&ctx);
	memset(tag, 0xa5, sizeof(tag));
	if(mp_crypto_kmac128(kmac_key, 0, kmac_msg4, 4, NULL, 0, tag, 32) != 0 || tag[0] != 0xa5)
		return(fail("shot key"));
	if(mp_crypto_kmac128(kmac_key, 32, NULL, 1, NULL, 0, tag, 32) != 0 || tag[0] != 0xa5)
		return(fail("shot data"));
	if(mp_crypto_kmac128(kmac_key, 32, kmac_msg4, 4, NULL, 0, NULL, 32) != 0)
		return(fail("shot tag"));
	return(0);
}

static int dispatch(void) {
	mp_crypto_mac_t mac;
	uint8_t tag[64];

	if(mp_crypto_mac_init(&mac, "KMAC128", kmac_key, 32) != TRUE || mp_crypto_mac_size(&mac) != 32u)
		return(fail("dispatch 128"));
	mp_crypto_mac_update(&mac, kmac_msg4, 4);
	if(mp_crypto_mac_final(&mac, tag) != 32u || memcmp(tag, kmac128_1, 32) != 0)
		return(tag_fail("dispatch 128", tag, 32));
	if(mp_crypto_mac_init(&mac, "kmac256", kmac_key, 32) != TRUE || mp_crypto_mac_size(&mac) != 64u)
		return(fail("dispatch 256"));
	mp_crypto_mac_update(&mac, kmac_msg4, 4);
	if(mp_crypto_mac_final(&mac, tag) != 64u)
		return(fail("dispatch 256 final"));
	if(mp_crypto_mac_init(&mac, "KMAC128", kmac_key, 0) != FALSE)
		return(fail("dispatch key"));
	if(mp_crypto_mac_init(&mac, "KMAC", kmac_key, 32) != FALSE)
		return(fail("dispatch other name"));
	return(0);
}

#ifdef MP_CRYPTO_SCA
static int entropy(void) {
	mp_crypto_kmac_t ctx;
	mp_crypto_mac_t mac;
	uint8_t tag[32];
	uint8_t s0[32];
	uint8_t s1[32];
	uint8_t held[32];
	unsigned int i;

	memset(tag, 0xa5, sizeof(tag));
	test_mask_entropy_fail = 1;
	if(mp_crypto_kmac128_init(&ctx, kmac_key, 32, NULL, 0) != FALSE)
		return(fail("entropy init"));
	if(mp_crypto_kmac128(kmac_key, 32, kmac_msg4, 4, NULL, 0, tag, 32) != 0 || tag[0] != 0xa5)
		return(fail("entropy shot"));
	if(mp_crypto_mac_init(&mac, "KMAC128", kmac_key, 32) != FALSE)
		return(fail("entropy dispatch"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_kmac128_init(&ctx, kmac_key, 32, NULL, 0) != TRUE)
		return(fail("entropy recover"));
	test_mask_entropy_fail = 1;
	mp_crypto_kmac_update(&ctx, kmac_msg4, 4);
	memset(tag, 0xa5, sizeof(tag));
	if(mp_crypto_kmac_final(&ctx, tag, 32) != 0 || tag[0] != 0xa5)
		return(fail("entropy update"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_kmac128_init(&ctx, kmac_key, 32, NULL, 0) != TRUE)
		return(fail("entropy final init"));
	mp_crypto_kmac_update(&ctx, kmac_msg4, 4);
	test_mask_entropy_fail = 1;
	memset(tag, 0xa5, sizeof(tag));
	if(mp_crypto_kmac_final(&ctx, tag, 32) != 0 || tag[0] != 0xa5)
		return(fail("entropy final"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_kmac128_init(&ctx, kmac_key, 32, NULL, 0) != TRUE)
		return(fail("shares init"));
	mp_crypto_kmac_update(&ctx, kmac_msg4, 4);
	if(mp_crypto_kmac_final_shares(&ctx, s0, s1, 32) != 32u)
		return(fail("shares"));
	for(i = 0; i < 32u; i++)
		held[i] = (uint8_t)(s0[i] ^ s1[i]);
	if(memcmp(held, kmac128_1, 32) != 0)
		return(tag_fail("shares", held, 32));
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
