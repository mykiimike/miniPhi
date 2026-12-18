/* Host vectors for BLAKE3. Not linked into the firmware.
 * The first test of the module: it includes the implementation. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE3
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include "../blake3.h"

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../blake3.c"
#include "kat.h"

static const char key_str[] = "whats the Elvish word for friend";
static const char ctx_str[] = "BLAKE3 2019-12-27 16:29:52 test vectors context";
static const unsigned int cuts[] = { 1, 63, 64, 896, 65, 1023, 1, 1024 };

static int fail(const char *what) {
	fprintf(stderr, "blake3 %s\n", what);
	return(1);
}

static void pattern(uint8_t *p, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)(i % 251u);
}

static int feed(mp_crypto_blake3_t *ctx, const uint8_t *in, unsigned int n, int split) {
	unsigned int off = 0, ci = 0;

	if(!split)
		return(mp_crypto_blake3_update(ctx, in, n) == TRUE ? 0 : -1);
	while(off < n) {
		unsigned int take = cuts[ci % 8u];

		if(take > n - off)
			take = n - off;
		if(mp_crypto_blake3_update(ctx, in + off, take) != TRUE)
			return(-1);
		off += take;
		ci++;
	}
	return(0);
}

static int run_mode(const char *name, int mode, const uint8_t *in, unsigned int n, const uint8_t *expect, int split) {
	mp_crypto_blake3_t ctx;
	uint8_t out[BLAKE3_KAT_OUT];
	uint8_t prefix[32];

	memset(out, 0xa5, sizeof(out));
	if(mode == 1) {
		if(mp_crypto_blake3_init_key(&ctx, key_str, 32) != TRUE)
			return(fail(name));
	}
	else if(mode == 2) {
		if(mp_crypto_blake3_init_derive(&ctx, ctx_str, (unsigned int)strlen(ctx_str)) != TRUE)
			return(fail(name));
	}
	else if(mp_crypto_blake3_init(&ctx) != TRUE)
		return(fail(name));
	if(feed(&ctx, in, n, split))
		return(fail(name));
	if(mp_crypto_blake3_final(&ctx, out, BLAKE3_KAT_OUT) != TRUE)
		return(fail(name));
	if(memcmp(out, expect, BLAKE3_KAT_OUT) != 0)
		return(fail(name));
	if(mp_crypto_blake3_final(&ctx, out, 32) != FALSE)
		return(fail("dead"));
	if(!split && mode == 0) {
		memset(prefix, 0xa5, sizeof(prefix));
		if(mp_crypto_blake3(in, n, prefix, 32) != TRUE || memcmp(prefix, expect, 32) != 0)
			return(fail("prefix"));
	}
	return(0);
}

static int kat_all(int split) {
	static uint8_t buf[4096];
	unsigned int i;
	static const unsigned int boundary[] = { 0, 64, 65, 1023, 1024, 1025, 2048, 2049, 4096 };

	for(i = 0; i < BLAKE3_KAT_N; i++) {
		unsigned int n = kat_len[i];
		int want = 1;

		if(split) {
			unsigned int b;

			want = 0;
			for(b = 0; b < sizeof(boundary) / sizeof(boundary[0]); b++) {
				if(boundary[b] == n)
					want = 1;
			}
		}
		if(!want)
			continue;
		pattern(buf, n);
		if(run_mode(split ? "split hash" : "hash", 0, buf, n, kat_hash[i], split))
			return(1);
		if(run_mode(split ? "split keyed" : "keyed", 1, buf, n, kat_keyed[i], split))
			return(1);
		if(run_mode(split ? "split derive" : "derive", 2, buf, n, kat_derive[i], split))
			return(1);
	}
	return(0);
}

static int seek_check(void) {
	mp_crypto_blake3_t ctx;
	uint8_t buf[1025], out[20];

	pattern(buf, sizeof(buf));
	if(mp_crypto_blake3_init(&ctx) != TRUE)
		return(fail("seek init"));
	if(mp_crypto_blake3_update(&ctx, buf, sizeof(buf)) != TRUE)
		return(fail("seek update"));
	memset(out, 0xa5, sizeof(out));
	if(mp_crypto_blake3_final_at(&ctx, 60, out, sizeof(out)) != TRUE)
		return(fail("seek final"));
	if(memcmp(out, kat_hash[10] + 60, sizeof(out)) != 0)
		return(fail("seek bytes"));
	return(0);
}

static int negatives(void) {
	mp_crypto_blake3_t ctx;
	uint8_t dig[32], held[32];
	uint8_t badkey[31];

	memset(dig, 0xa5, sizeof(dig));
	memset(held, 0xa5, sizeof(held));
	if(mp_crypto_blake3_init(NULL) != FALSE)
		return(fail("null ctx"));
	if(mp_crypto_blake3_init_key(&ctx, NULL, 32) != FALSE || ctx.dead != 1)
		return(fail("null key"));
	memset(badkey, 1, sizeof(badkey));
	if(mp_crypto_blake3_init_key(&ctx, badkey, 31) != FALSE || ctx.dead != 1)
		return(fail("short key"));
	if(mp_crypto_blake3_init_key(&ctx, badkey, 33) != FALSE)
		return(fail("long key"));
	if(mp_crypto_blake3_init_key(&ctx, NULL, 0) != TRUE)
		return(fail("zero key"));
	if(mp_crypto_blake3_final(&ctx, dig, 32) != TRUE || memcmp(dig, kat_hash[0], 32) != 0)
		return(fail("zero key digest"));
	if(mp_crypto_blake3_init(&ctx) != TRUE)
		return(fail("reinit"));
	if(mp_crypto_blake3_update(&ctx, NULL, 4) != FALSE)
		return(fail("null data"));
	if(mp_crypto_blake3_update(&ctx, ctx.block, MP_CRYPTO_BLAKE3_BLOCK) != FALSE || ctx.dead)
		return(fail("overlapping input"));
	if(mp_crypto_blake3_update(&ctx, "abc", 3) != TRUE)
		return(fail("after null"));
	if(mp_crypto_blake3_final(&ctx, NULL, 32) != FALSE)
		return(fail("null out"));
	if(mp_crypto_blake3_final(&ctx, dig, 32) != TRUE)
		return(fail("after null out"));
	if(mp_crypto_blake3(NULL, 4, held, 32) != FALSE || held[0] != 0xa5)
		return(fail("shot null"));
	if(mp_crypto_blake3("abc", 3, NULL, 32) != FALSE)
		return(fail("shot null out"));
	if(mp_crypto_blake3_init(&ctx) != TRUE)
		return(fail("empty final"));
	if(mp_crypto_blake3_final(&ctx, NULL, 0) != TRUE)
		return(fail("empty final"));
	if(mp_crypto_blake3_update(&ctx, "a", 1) != FALSE)
		return(fail("after empty"));
	if(mp_crypto_blake3_init(&ctx) != TRUE)
		return(fail("length"));
	ctx.chunk_counter = UINT64_MAX >> 10;
	ctx.blocks_compressed = 15;
	ctx.block_len = 63;
	memset(dig, 0xa5, sizeof(dig));
	if(mp_crypto_blake3_update(&ctx, "a", 1) != FALSE || ctx.dead != 1)
		return(fail("length"));
	if(mp_crypto_blake3_final(&ctx, dig, 32) != FALSE || dig[0] != 0xa5)
		return(fail("length final"));
	if(mp_crypto_blake3_init_derive(&ctx, NULL, 4) != FALSE || ctx.dead != 1)
		return(fail("derive null"));
	if(mp_crypto_blake3_init_derive(&ctx, ctx.block, 4) != FALSE || ctx.dead != 1)
		return(fail("derive context overlap"));
	if(mp_crypto_blake3_init_key(&ctx, ctx.block, 32) != FALSE || ctx.dead != 1)
		return(fail("key context overlap"));
	if(mp_crypto_blake3_keyed(NULL, "", 0, dig, 32) != FALSE)
		return(fail("keyed shot"));
	if(sizeof(mp_crypto_blake3_t) < MP_CRYPTO_BLAKE3_STACK_BYTES)
		return(fail("context size"));
	if(MP_CRYPTO_BLAKE3_CTX_BYTES != sizeof(mp_crypto_blake3_t))
		return(fail("context bytes"));
	return(0);
}

#ifdef MP_CRYPTO_SCA
static int shares_match(const uint8_t *a, const uint8_t *b, const uint8_t *expect, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++) {
		if((uint8_t)(a[i] ^ b[i]) != expect[i])
			return(0);
	}
	return(1);
}

static int sca_checks(void) {
	mp_crypto_blake3_t ctx;
	uint8_t buf[1025];
	uint8_t dig[BLAKE3_KAT_OUT], dig2[32];
	uint8_t k0[32], k1[32], saved[32];
	uint8_t m0[80], m1[80];
	uint8_t s0[32], s1[32];
	unsigned int i;

	pattern(buf, sizeof(buf));
	test_mask_entropy_fail = 1;
	if(mp_crypto_blake3(buf, 64, dig, 32) != TRUE || memcmp(dig, kat_hash[3], 32) != 0)
		return(fail("unkeyed entropy"));
	if(mp_crypto_blake3_init_key(&ctx, key_str, 32) != FALSE || ctx.dead != 1)
		return(fail("entropy init"));
	memset(dig, 0xa5, 32);
	if(mp_crypto_blake3_final(&ctx, dig, 32) != FALSE || dig[0] != 0xa5)
		return(fail("entropy dead"));
	if(mp_crypto_blake3_init_derive(&ctx, ctx_str, (unsigned int)strlen(ctx_str)) != FALSE)
		return(fail("entropy derive"));
	if(mp_crypto_blake3_init_secret(&ctx) != FALSE || ctx.dead != 1)
		return(fail("entropy secret"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_blake3_init_key(&ctx, key_str, 32) != TRUE)
		return(fail("key clear"));
	for(i = 0; i < 8; i++) {
		if(ctx.key[i] != 0)
			return(fail("key clear"));
	}
	if(mp_crypto_blake3_update(&ctx, buf, 65) != TRUE || mp_crypto_blake3_final(&ctx, dig, 32) != TRUE)
		return(fail("keyed resume"));
	if(memcmp(dig, kat_keyed[4], 32) != 0)
		return(fail("keyed resume"));
	memcpy(saved, key_str, 32);
	for(i = 0; i < 32; i++) {
		k1[i] = (uint8_t)(0x5au + i);
		k0[i] = (uint8_t)(saved[i] ^ k1[i]);
	}
	{
		uint8_t k0b[32];

		memcpy(k0b, k0, 32);
		if(mp_crypto_blake3_init_key_shares(&ctx, k0, NULL, 32) != FALSE)
			return(fail("half key"));
		if(memcmp(k0, k0b, 32) != 0)
			return(fail("half key written"));
	}
	if(ctx.dead != 1)
		return(fail("half key dead"));
	if(mp_crypto_blake3_init_key_shares(&ctx, k0, k1, 32) != TRUE)
		return(fail("shares init"));
	if(memcmp(k0, saved, 32) == 0)
		return(fail("shares alias"));
	for(i = 0; i < 80; i++) {
		m1[i] = (uint8_t)(0x11u + i);
		m0[i] = (uint8_t)(buf[i] ^ m1[i]);
	}
	if(mp_crypto_blake3_update_shares(&ctx, m0, m1, 80) != TRUE)
		return(fail("shares update"));
	if(mp_crypto_blake3_final_shares(&ctx, s0, s0, 32) != FALSE)
		return(fail("shares overlap"));
	memset(s1, 0xa5, sizeof(s1));
	if(mp_crypto_blake3_init_key(&ctx, key_str, 32) != TRUE ||
		mp_crypto_blake3_final_shares(&ctx, NULL, s1, sizeof(s1)) != FALSE ||
		ctx.dead != 1 || s1[0] != 0xa5)
		return(fail("missing first output share"));
	if(mp_crypto_blake3_init_key_shares(&ctx, k0, k1, 32) != TRUE)
		return(fail("shares reinit"));
	if(mp_crypto_blake3_update_secret(&ctx, buf, 80) != TRUE)
		return(fail("secret update"));
	if(mp_crypto_blake3_final_shares(&ctx, s0, s1, 32) != TRUE)
		return(fail("shares final"));
	if(mp_crypto_blake3_init_key(&ctx, key_str, 32) != TRUE)
		return(fail("shares ref"));
	if(mp_crypto_blake3_update(&ctx, buf, 80) != TRUE || mp_crypto_blake3_final(&ctx, dig2, 32) != TRUE)
		return(fail("shares ref"));
	if(!shares_match(s0, s1, dig2, 32))
		return(fail("shares xor"));
	if(mp_crypto_blake3_init_key(&ctx, key_str, 32) != TRUE ||
		mp_crypto_blake3_update(&ctx, buf, 80) != TRUE ||
		mp_crypto_blake3_final_at(&ctx, 3, dig, 5) != TRUE ||
		memcmp(dig, dig2 + 3, 5) != 0)
		return(fail("masked mid-word output"));
	if(mp_crypto_blake3_init(&ctx) != TRUE)
		return(fail("public secret"));
	if(mp_crypto_blake3_update_secret(&ctx, buf, 16) != FALSE || ctx.dead != 1)
		return(fail("public secret"));
	if(mp_crypto_blake3_init_secret(&ctx) != TRUE)
		return(fail("init secret"));
	if(mp_crypto_blake3_update_secret(&ctx, buf, 1025) != TRUE)
		return(fail("secret tree"));
	if(mp_crypto_blake3_final(&ctx, dig, 32) != TRUE || memcmp(dig, kat_hash[10], 32) != 0)
		return(fail("secret domain"));
	if(mp_crypto_blake3_init_key(&ctx, key_str, 32) != TRUE)
		return(fail("entropy mid"));
	test_mask_entropy_fail = 1;
	if(mp_crypto_blake3_update(&ctx, buf, 16) != FALSE || ctx.dead != 0)
		return(fail("entropy mid"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_blake3_update(&ctx, buf, 16) != TRUE || mp_crypto_blake3_final(&ctx, dig, 32) != TRUE)
		return(fail("entropy resume"));
	if(mp_crypto_blake3_keyed(key_str, buf, 16, dig2, 32) != TRUE || memcmp(dig, dig2, 32) != 0)
		return(fail("entropy resume"));
	if(mp_crypto_blake3_init_derive(&ctx, ctx_str, (unsigned int)strlen(ctx_str)) != TRUE)
		return(fail("derive secret"));
	if(ctx.masked != 1)
		return(fail("derive masked"));
	if(mp_crypto_blake3_update_secret(&ctx, buf, 64) != TRUE || mp_crypto_blake3_final_shares(&ctx, s0, s1, 32) != TRUE)
		return(fail("derive secret"));
	if(mp_crypto_blake3_derive(ctx_str, (unsigned int)strlen(ctx_str), buf, 64, dig2, 32) != TRUE)
		return(fail("derive ref"));
	if(!shares_match(s0, s1, dig2, 32))
		return(fail("derive xor"));
	test_mask_entropy_fail = 0;
	return(0);
}
#endif

int main(void) {
	uint8_t a[3] = { 'a', 'b', 'c' };
	uint8_t ha[32], hk[32];

	if(sizeof(key_str) - 1 != 32)
		return(fail("key length"));
	if(kat_all(0))
		return(1);
	if(kat_all(1))
		return(1);
	if(seek_check())
		return(1);
	if(negatives())
		return(1);
	if(mp_crypto_blake3(a, 3, ha, 32) != TRUE)
		return(fail("abc"));
	if(mp_crypto_blake3_keyed(key_str, a, 3, hk, 32) != TRUE)
		return(fail("abc key"));
	if(memcmp(ha, hk, 32) == 0)
		return(fail("keyed domain"));
#ifdef MP_CRYPTO_SCA
	if(sca_checks())
		return(1);
#endif
	return(0);
}
