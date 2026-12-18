/* Host vectors for SipHash-2-4. Not linked into the firmware.
 * The first include of the implementation is what ctlint compiles.
 */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_MAC_SIPHASH
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include "../siphash.h"

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../siphash.c"
#include "vectors.h"

static int fail(const char *what) {
	fprintf(stderr, "siphash %s\n", what);
	return(1);
}

static int tag_fail(const char *what, const uint8_t *got) {
	unsigned int i;

	fprintf(stderr, "siphash %s ", what);
	for(i = 0; i < 8u; i++)
		fprintf(stderr, "%02x", got[i]);
	fprintf(stderr, "\n");
	return(1);
}

static void fill_msg(uint8_t *m, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		m[i] = (uint8_t)i;
}

static void fill_key(uint8_t key[16]) {
	unsigned int i;

	for(i = 0; i < 16u; i++)
		key[i] = (uint8_t)i;
}

static int wiped(const mp_crypto_siphash_t *ctx) {
	mp_crypto_siphash_t c, z;

	if(!ctx->dead)
		return(0);
	c = *ctx;
	c.dead = 0;
	memset(&z, 0, sizeof(z));
	return(memcmp(&c, &z, sizeof(z)) == 0);
}

static int shot(const uint8_t *key, const uint8_t *msg, unsigned int n, uint8_t tag[8]) {
	return(mp_crypto_siphash(key, 16, msg, n, tag) == TRUE);
}

static int stream_at(const uint8_t *key, const uint8_t *msg, unsigned int n, unsigned int cut, uint8_t tag[8]) {
	mp_crypto_siphash_t ctx;

	if(cut > n)
		return(0);
	if(mp_crypto_siphash_init(&ctx, key, 16) != TRUE)
		return(0);
	if(mp_crypto_siphash_update(&ctx, msg, cut) != TRUE)
		return(0);
	if(mp_crypto_siphash_update(&ctx, NULL, 0) != TRUE)
		return(0);
	if(mp_crypto_siphash_update(&ctx, msg + cut, n - cut) != TRUE)
		return(0);
	if(mp_crypto_siphash_final(&ctx, tag) != TRUE)
		return(0);
	return(1);
}

static int expect_msg(const char *what, const uint8_t *key, const uint8_t *msg, unsigned int n, const uint8_t ref[8]) {
	uint8_t tag[8], extra[9];
	unsigned int cut;

	memset(extra, 0xa5, sizeof(extra));
	if(!shot(key, msg, n, extra))
		return(fail(what));
	if(extra[8] != 0xa5 || memcmp(extra, ref, 8) != 0)
		return(tag_fail(what, extra));
	if(!stream_at(key, msg, n, 0, tag) || memcmp(tag, ref, 8) != 0)
		return(tag_fail(what, tag));
	if(!stream_at(key, msg, n, n, tag) || memcmp(tag, ref, 8) != 0)
		return(tag_fail(what, tag));
	if(n > 0 && (!stream_at(key, msg, n, 1, tag) || memcmp(tag, ref, 8) != 0))
		return(tag_fail(what, tag));
	if(n >= 8u && (!stream_at(key, msg, n, 8, tag) || memcmp(tag, ref, 8) != 0))
		return(tag_fail(what, tag));
	cut = n / 2u;
	if(!stream_at(key, msg, n, cut, tag) || memcmp(tag, ref, 8) != 0)
		return(tag_fail(what, tag));
	if(n <= 64u) {
		mp_crypto_siphash_t ctx;
		unsigned int i;

		if(mp_crypto_siphash_init(&ctx, key, 16) != TRUE)
			return(fail(what));
		for(i = 0; i < n; i++) {
			if(mp_crypto_siphash_update(&ctx, msg + i, 1) != TRUE)
				return(fail(what));
		}
		if(mp_crypto_siphash_final(&ctx, tag) != TRUE || memcmp(tag, ref, 8) != 0)
			return(tag_fail(what, tag));
		if(!wiped(&ctx))
			return(fail("cleanup"));
	}
	return(0);
}

static int lengths(const uint8_t *key) {
	uint8_t msg[1009];
	static const struct {
		unsigned int n;
		const uint8_t *ref;
		const char *name;
	} longv[] = {
		{ 64, sip_ref_64, "len 64" },
		{ 255, sip_ref_255, "len 255" },
		{ 256, sip_ref_256, "len 256" },
		{ 257, sip_ref_257, "len 257" },
		{ 1009, sip_ref_1009, "len 1009" },
	};
	unsigned int i;

	fill_msg(msg, sizeof(msg));
	for(i = 0; i < 64u; i++) {
		if(expect_msg("ref", key, msg, i, sip_ref[i]))
			return(1);
	}
	for(i = 0; i < sizeof(longv) / sizeof(longv[0]); i++) {
		if(expect_msg(longv[i].name, key, msg, longv[i].n, longv[i].ref))
			return(1);
	}
	return(0);
}

static int failures(const uint8_t *key, const uint8_t *msg) {
	mp_crypto_siphash_t ctx;
	uint8_t tag[8];
	uint8_t alias[16];
	unsigned int i;

	if(mp_crypto_siphash_init(NULL, key, 16) != FALSE)
		return(fail("null ctx"));
	if(mp_crypto_siphash_init(&ctx, NULL, 16) != FALSE || !wiped(&ctx))
		return(fail("null key"));
	if(mp_crypto_siphash_init(&ctx, key, 0) != FALSE || !wiped(&ctx))
		return(fail("key 0"));
	if(mp_crypto_siphash_init(&ctx, key, 15) != FALSE || !wiped(&ctx))
		return(fail("key 15"));
	if(mp_crypto_siphash_init(&ctx, key, 17) != FALSE || !wiped(&ctx))
		return(fail("key 17"));
	memset(tag, 0xa5, sizeof(tag));
	if(mp_crypto_siphash_final(&ctx, tag) != FALSE || tag[0] != 0xa5)
		return(fail("final dead"));
	if(mp_crypto_siphash_update(&ctx, msg, 1) != FALSE)
		return(fail("update dead"));

	if(mp_crypto_siphash_init(&ctx, key, 16) != TRUE)
		return(fail("init"));
	if(mp_crypto_siphash_update(&ctx, NULL, 1) != FALSE || ctx.dead)
		return(fail("null data"));
	if(mp_crypto_siphash_update(&ctx, NULL, 0) != TRUE || ctx.dead)
		return(fail("empty update"));
	memset(tag, 0xa5, sizeof(tag));
	if(mp_crypto_siphash_final(&ctx, NULL) != FALSE || ctx.dead)
		return(fail("null tag"));
	if(mp_crypto_siphash_final(&ctx, (uint8_t *)&ctx) != FALSE || ctx.dead)
		return(fail("tag overlap"));
	if(mp_crypto_siphash_update(&ctx, msg, 4) != TRUE)
		return(fail("resume"));
	if(mp_crypto_siphash_final(&ctx, tag) != TRUE || !wiped(&ctx))
		return(fail("final"));
	if(tag[0] == 0xa5)
		return(fail("tag written"));
	memset(tag, 0xa5, sizeof(tag));
	if(mp_crypto_siphash_final(&ctx, tag) != FALSE || tag[0] != 0xa5 || !ctx.dead)
		return(fail("second final"));
	if(mp_crypto_siphash_update(&ctx, msg, 1) != FALSE)
		return(fail("update after"));
	mp_crypto_siphash_free(&ctx);
	if(!wiped(&ctx))
		return(fail("free"));
	mp_crypto_siphash_free(NULL);
	mp_crypto_siphash_free(&ctx);

	memset(tag, 0xa5, sizeof(tag));
	if(mp_crypto_siphash(NULL, 16, msg, 1, tag) != FALSE || tag[0] != 0xa5)
		return(fail("shot key"));
	if(mp_crypto_siphash(key, 16, NULL, 1, tag) != FALSE || tag[0] != 0xa5)
		return(fail("shot data"));
	if(mp_crypto_siphash(key, 16, msg, 0, NULL) != FALSE)
		return(fail("shot tag"));
	if(mp_crypto_siphash(key, 15, msg, 1, tag) != FALSE || tag[0] != 0xa5)
		return(fail("shot len"));

	memcpy(alias, key, 16);
	if(!shot(alias, alias, 16, tag))
		return(fail("alias"));
	{
		uint8_t separate[16], tag2[8];

		memcpy(separate, key, 16);
		if(!shot(key, separate, 16, tag2) || memcmp(tag, tag2, 8) != 0)
			return(fail("alias"));
	}
	for(i = 0; i < 16u; i++)
		alias[i] = key[i];
	if(!shot(key, msg, 8, alias))
		return(fail("tag in msg"));
	{
		uint8_t tag2[8];

		if(!shot(key, msg, 8, tag2) || memcmp(alias, tag2, 8) != 0)
			return(fail("tag in msg"));
	}
	(void)msg;
	return(0);
}

#ifdef MP_CRYPTO_SCA
static int plain_clear(const mp_crypto_siphash_t *ctx) {
	unsigned int i;

	for(i = 0; i < 4u; i++) {
		if(ctx->v[i] != 0)
			return(0);
	}
	for(i = 0; i < 8u; i++) {
		if(ctx->buf[i] != 0)
			return(0);
	}
	return(1);
}

static uint64_t load8(const uint8_t *p) {
	uint64_t w = 0;
	unsigned int i;

	for(i = 0; i < 8u; i++)
		w |= (uint64_t)p[i] << (8u * i);
	return(w);
}

static int shares(const uint8_t *key, const uint8_t *msg) {
	mp_crypto_siphash_t ctx;
	uint8_t k0[16], k1[16], m0[3], m1[3];
	uint8_t s0[8], s1[8], tag[8], held[8], big[24];
	uint64_t k0w, k1w, expect[4];
	unsigned int i;
	static const uint8_t rawk_msg[3] = { 0x10, 0x11, 0x12 };

	k1w = 0;
	for(i = 0; i < 16u; i++) {
		k1[i] = (uint8_t)(0xa0 + i);
		k0[i] = (uint8_t)(key[i] ^ k1[i]);
	}
	if(mp_crypto_siphash_init(&ctx, key, 16) != TRUE)
		return(fail("masked init"));
	if(!ctx.masked || ctx.dead || !plain_clear(&ctx))
		return(fail("clear state"));
	k0w = load8(key);
	k1w = load8(key + 8);
	expect[0] = 0x736f6d6570736575ULL ^ k0w;
	expect[1] = 0x646f72616e646f6dULL ^ k1w;
	expect[2] = 0x6c7967656e657261ULL ^ k0w;
	expect[3] = 0x7465646279746573ULL ^ k1w;
	for(i = 0; i < 4u; i++) {
		uint64_t opened = ctx.sh_v[i][0] ^ ctx.sh_v[i][1];

		if(opened != expect[i] || ctx.sh_v[i][1] == 0)
			return(fail("init shares"));
	}
	if(mp_crypto_siphash_update(&ctx, msg, 3) != TRUE || !plain_clear(&ctx) || ctx.used != 3)
		return(fail("public partial"));
	if((ctx.sh_buf[0] ^ ctx.sh_buf[1]) != (uint64_t)msg[0] + ((uint64_t)msg[1] << 8) + ((uint64_t)msg[2] << 16))
		return(fail("public partial"));
	mp_crypto_siphash_free(&ctx);

	if(!shot(key, rawk_msg, 3, tag))
		return(fail("secret ref"));
	if(mp_crypto_siphash_init_shares(&ctx, k0, NULL, 16) != FALSE || !wiped(&ctx))
		return(fail("half key"));
	if(mp_crypto_siphash_init_shares(&ctx, k0, k1, 15) != FALSE || !wiped(&ctx))
		return(fail("share len"));
	if(mp_crypto_siphash_init_shares(&ctx, k0, k1, 16) != TRUE)
		return(fail("init shares"));
	if(!plain_clear(&ctx))
		return(fail("init shares clear"));
	m1[0] = 0x11; m1[1] = 0x22; m1[2] = 0x33;
	m0[0] = (uint8_t)(rawk_msg[0] ^ m1[0]);
	m0[1] = (uint8_t)(rawk_msg[1] ^ m1[1]);
	m0[2] = (uint8_t)(rawk_msg[2] ^ m1[2]);
	if(mp_crypto_siphash_update_shares(&ctx, m0, NULL, 3) != FALSE || !wiped(&ctx))
		return(fail("half msg"));
	if(mp_crypto_siphash_init_shares(&ctx, k0, k1, 16) != TRUE)
		return(fail("init shares"));
	if(mp_crypto_siphash_update_secret(&ctx, NULL, 3) != FALSE || !wiped(&ctx))
		return(fail("secret null"));
	if(mp_crypto_siphash_init_shares(&ctx, k0, k1, 16) != TRUE)
		return(fail("init shares"));
	if(mp_crypto_siphash_update_secret(&ctx, rawk_msg, 3) != TRUE || !plain_clear(&ctx))
		return(fail("secret partial"));
	if(ctx.sh_buf[1] == 0)
		return(fail("secret recombined"));
	if((ctx.sh_buf[0] ^ ctx.sh_buf[1]) != (uint64_t)rawk_msg[0] + ((uint64_t)rawk_msg[1] << 8) + ((uint64_t)rawk_msg[2] << 16))
		return(fail("secret partial"));
	memset(s0, 0xa5, sizeof(s0));
	memset(s1, 0xa5, sizeof(s1));
	if(mp_crypto_siphash_final_shares(&ctx, s0, s0) != FALSE || s0[0] != 0xa5 || !wiped(&ctx))
		return(fail("overlap same"));
	if(mp_crypto_siphash_init_shares(&ctx, k0, k1, 16) != TRUE)
		return(fail("overlap"));
	if(mp_crypto_siphash_update_shares(&ctx, m0, m1, 3) != TRUE)
		return(fail("overlap"));
	memset(big, 0xa5, sizeof(big));
	if(mp_crypto_siphash_final_shares(&ctx, big + 1, big) != FALSE || big[0] != 0xa5 || big[1] != 0xa5 || !wiped(&ctx))
		return(fail("overlap partial"));
	if(mp_crypto_siphash_init_shares(&ctx, k0, k1, 16) != TRUE)
		return(fail("overlap ctx"));
	memset(s0, 0xa5, sizeof(s0));
	if(mp_crypto_siphash_final_shares(&ctx, (uint8_t *)&ctx, s0) != FALSE || s0[0] != 0xa5 || !wiped(&ctx))
		return(fail("overlap ctx"));
	if(mp_crypto_siphash_init_shares(&ctx, k0, k1, 16) != TRUE)
		return(fail("shares final"));
	if(mp_crypto_siphash_update(&ctx, rawk_msg, 3) != TRUE)
		return(fail("shares final"));
	if(mp_crypto_siphash_final_shares(&ctx, big, big + 8) != TRUE || !wiped(&ctx))
		return(fail("shares adjacent"));
	for(i = 0; i < 8u; i++)
		held[i] = (uint8_t)(big[i] ^ big[8u + i]);
	if(memcmp(held, tag, 8) != 0)
		return(tag_fail("shares", held));
	for(i = 0; i < 8u; i++) {
		if(big[8u + i] != 0)
			break;
	}
	if(i == 8u)
		return(fail("shares opened"));

	test_mask_entropy_fail = 1;
	memset(tag, 0xa5, sizeof(tag));
	if(mp_crypto_siphash_init(&ctx, key, 16) != FALSE || !wiped(&ctx))
		return(fail("entropy init"));
	if(mp_crypto_siphash(key, 16, msg, 4, tag) != FALSE || tag[0] != 0xa5)
		return(fail("entropy shot"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_siphash_init(&ctx, key, 16) != TRUE)
		return(fail("entropy resume"));
	if(mp_crypto_siphash_update(&ctx, msg, 8) != TRUE)
		return(fail("entropy resume"));
	test_mask_entropy_fail = 1;
	if(mp_crypto_siphash_update(&ctx, msg + 8, 8) != FALSE || ctx.dead)
		return(fail("entropy update"));
	memset(tag, 0xa5, sizeof(tag));
	if(mp_crypto_siphash_final(&ctx, tag) != FALSE || tag[0] != 0xa5 || ctx.dead)
		return(fail("entropy final"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_siphash_update(&ctx, msg + 8, 8) != TRUE)
		return(fail("entropy retry"));
	if(mp_crypto_siphash_final(&ctx, tag) != TRUE)
		return(fail("entropy retry"));
	if(!shot(key, msg, 16, held) || memcmp(tag, held, 8) != 0)
		return(tag_fail("entropy retry", tag));
	test_mask_entropy_fail = 1;
	if(mp_crypto_siphash_init_shares(&ctx, k0, k1, 16) != FALSE || !wiped(&ctx))
		return(fail("entropy shares"));
	test_mask_entropy_fail = 0;
	return(0);
}
#endif

int main(void) {
	uint8_t key[16], msg[64];
	uint8_t zkey[16], ff[16], rev[16], tag[8];
	unsigned int i;

	fill_key(key);
	fill_msg(msg, sizeof(msg));
	if(lengths(key))
		return(1);
	if(failures(key, msg))
		return(1);
	memset(zkey, 0, sizeof(zkey));
	if(expect_msg("zero", zkey, msg, 0, sip_ref_zero_empty))
		return(1);
	memset(ff, 0xff, sizeof(ff));
	if(expect_msg("ff", ff, (const uint8_t *)"abc", 3, sip_ref_ff_abc))
		return(1);
	for(i = 0; i < 16u; i++)
		rev[i] = (uint8_t)(15u - i);
	if(expect_msg("rev", rev, (const uint8_t *)"hi", 2, sip_ref_rev_hi))
		return(1);
	if(!shot(key, NULL, 0, tag) || memcmp(tag, sip_ref[0], 8) != 0)
		return(tag_fail("empty null", tag));
#ifdef MP_CRYPTO_SCA
	if(shares(key, msg))
		return(1);
#endif
	return(0);
}
