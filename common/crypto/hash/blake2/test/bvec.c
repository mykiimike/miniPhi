/* Host vectors for BLAKE2b. Not linked into the firmware. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE2
#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_MAC
#include <mp.h>
#include <crypto/blake2.h>
#include <crypto/hash.h>
#include <crypto/mac.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../blake2s.c"
#include "../blake2b.c"
#include "../../index.c"
#include "../../../mac/index.c"

static int fail(const char *what) {
	fprintf(stderr, "blake2b %s\n", what);
	return(1);
}

static int unhex(uint8_t *out, const char *hex) {
	size_t n = strlen(hex), i;

	if(n & 1u)
		return(-1);
	for(i = 0; i < n; i += 2) {
		unsigned v;

		if(sscanf(hex + i, "%2x", &v) != 1)
			return(-1);
		out[i / 2] = (uint8_t)v;
	}
	return((int)(n / 2));
}

static int expect(const char *name, const void *data, unsigned int n, const void *key, unsigned int keylen, unsigned int outlen, const char *hex) {
	uint8_t dig[64], ref[64], held[64];
	mp_crypto_blake2b_t ctx;
	int rn;

	rn = unhex(ref, hex);
	if(rn != (int)outlen)
		return(fail("hex"));
	memset(dig, 0xa5, sizeof(dig));
	if(keylen) {
		if(mp_crypto_blake2b_init_key(&ctx, key, keylen, outlen) != TRUE)
			return(fail(name));
	}
	else if(mp_crypto_blake2b_init(&ctx, outlen) != TRUE)
		return(fail(name));
	if(mp_crypto_blake2b_update(&ctx, data, n) != TRUE)
		return(fail(name));
	if(mp_crypto_blake2b_final(&ctx, dig) != TRUE)
		return(fail(name));
	if(memcmp(dig, ref, outlen) != 0)
		return(fail(name));
	if(mp_crypto_blake2b_final(&ctx, dig) != FALSE)
		return(fail("dead"));
	if(!keylen) {
		memset(held, 0xa5, sizeof(held));
		if(mp_crypto_blake2b(data, n, held, outlen) != TRUE || memcmp(held, ref, outlen) != 0)
			return(fail(name));
	}
	return(0);
}

int main(void) {
	uint8_t dig[64], block[129], key[64];
	mp_crypto_blake2b_t ctx;
	mp_crypto_mac_t mac;
	unsigned int i;
	static const char *empty = "786a02f742015903c6c6fd852552d272912f4740e15847618a86e217f71f5419d25e1031afee585313896444934eb04b903a685b1448b755d56f701afe9be2ce";
	static const char *abc = "ba80a53f981c4d0d6a2797b69f12f6e94c212f14685ac4b74b12bb6fdbffa2d17d87c5392aab792dc252d5de4533cc9518d38aa8dbf1925ab92386edd4009923";
	static const char *abc32 = "bddd813c634239723171ef3fee98579b94964e3bb1cb3e427262c8c068d52319";
	static const char *abc1 = "6b";
	static const char *abckey = "5c6a9a4ae911c02fb7e71a991eb9aea371ae993d4842d206e6020d46f5e41358c6d5c277c110ef86c959ed63e6ecaaaceaaff38019a43264ae06acf73b9550b1";
	static const char *abck64 = "8c6720fdeca54ddd7f179b368348eca9f5c3805adf2ae471a038684fca2235638f095ad4df65063389045134e0a2e84d10b5180eb695c9be870ff9918e0c8df0";
	static const char *a127 = "94596b9d6199c807c40ae1a935f3633ba5a8dd5655f7f1bd44f5285b1ce8dbb0054771eba409539df85a963296d28788807105153c90fa3ec3d761228e90f8b8";
	static const char *a128 = "fc6c71f688f43ea7d60817478808f3cac753e61571865c95adbc2d9122c943a76b92c2cb1047ef3fe7bf6e436ec1d0a99a9e5b216780bf7fed9d7ca91d3a8f3b";
	static const char *a129 = "55e6e0eb418149a8af92fd9ddc99254781b2f522a131b4f4d984404b71a00e1167b8124d5dcddd4c6977b299392335d6edd303da6d344d74bbef2d38101b232b";
	static const char *a128k = "bc81a80bc53a09377ec200d709bff104fdcf1c4bd6946e2774ec7de6902fa82df1ad16b010b3c0d2cd2fa0b410d36c59f399f3dd466408fa0a86fee6d2686b60";

	if(expect("empty", "", 0, NULL, 0, 64, empty))
		return(1);
	if(expect("abc", "abc", 3, NULL, 0, 64, abc))
		return(1);
	if(expect("abc32", "abc", 3, NULL, 0, 32, abc32))
		return(1);
	if(expect("abc1", "abc", 3, NULL, 0, 1, abc1))
		return(1);
	{
		uint8_t full[64], shortb[32];

		if(mp_crypto_blake2b("abc", 3, full, 64) != TRUE || mp_crypto_blake2b("abc", 3, shortb, 32) != TRUE)
			return(fail("domain"));
		if(memcmp(full, shortb, 32) == 0)
			return(fail("not a truncation"));
	}
	if(expect("key", "abc", 3, "key", 3, 64, abckey))
		return(1);
	memset(key, 'k', 64);
	if(expect("key64", "abc", 3, key, 64, 64, abck64))
		return(1);
	memset(block, 'a', sizeof(block));
	if(expect("a127", block, 127, NULL, 0, 64, a127))
		return(1);
	if(expect("a128", block, 128, NULL, 0, 64, a128))
		return(1);
	if(expect("a129", block, 129, NULL, 0, 64, a129))
		return(1);
	if(expect("a128k", block, 128, "key", 3, 64, a128k))
		return(1);
	{
		uint8_t ref[64];

		unhex(ref, a129);
		if(mp_crypto_blake2b_init(&ctx, 64) != TRUE
			|| mp_crypto_blake2b_update(&ctx, block, 127) != TRUE
			|| mp_crypto_blake2b_update(&ctx, block + 127, 1) != TRUE
			|| mp_crypto_blake2b_update(&ctx, block + 128, 1) != TRUE
			|| mp_crypto_blake2b_final(&ctx, dig) != TRUE || memcmp(dig, ref, 64))
			return(fail("streaming at block boundary"));
	}

	memset(dig, 0xa5, sizeof(dig));
	if(mp_crypto_blake2b_init(&ctx, 0) != FALSE || mp_crypto_blake2b_init(&ctx, 65) != FALSE)
		return(fail("outlen"));
	if(mp_crypto_blake2b_init_key(&ctx, NULL, 1, 64) != FALSE)
		return(fail("null key"));
	if(mp_crypto_blake2b_init_key(&ctx, key, 65, 64) != FALSE)
		return(fail("long key"));
	if(mp_crypto_blake2b_init_key(&ctx, ctx.block, 3, 64) != FALSE || !ctx.dead)
		return(fail("key overlaps context"));
	if(mp_crypto_blake2b_update(&ctx, "a", 1) != FALSE)
		return(fail("dead update"));
	if(mp_crypto_blake2b_init(&ctx, 64) != TRUE)
		return(fail("reinit"));
	if(mp_crypto_blake2b_update(&ctx, NULL, 1) != FALSE || ctx.dead)
		return(fail("null data"));
	if(mp_crypto_blake2b_final(&ctx, NULL) != FALSE || ctx.dead)
		return(fail("null dig"));
	if(mp_crypto_blake2b_update(&ctx, "abc", 3) != TRUE
		|| mp_crypto_blake2b_update(&ctx, ctx.block, 3) != FALSE
		|| mp_crypto_blake2b_final(&ctx, ctx.block) != FALSE || ctx.dead
		|| ctx.used != 3 || memcmp(ctx.block, "abc", 3))
		return(fail("buffer overlaps context"));
	if(mp_crypto_blake2b(NULL, 1, dig, 64) != FALSE || dig[0] != 0xa5)
		return(fail("shot null"));
	if(mp_crypto_blake2b("abc", 3, NULL, 64) != FALSE)
		return(fail("shot nodig"));

	if(mp_crypto_blake2b_init(&ctx, 64) != TRUE)
		return(fail("count"));
	ctx.t0 = UINT64_MAX - 16;
	ctx.t1 = UINT64_MAX;
	ctx.used = 32;
	memset(ctx.block, 1, 32);
	if(mp_crypto_blake2b_final(&ctx, dig) != FALSE || dig[0] != 0xa5 || !ctx.dead)
		return(fail("counter"));
	if(mp_crypto_blake2b_init(&ctx, 64) != TRUE)
		return(fail("counter carry init"));
	ctx.t0 = UINT64_MAX - 127;
	ctx.t1 = 7;
	if(mp_crypto_blake2b_update(&ctx, block, sizeof(block)) != TRUE || ctx.t1 != 8 || ctx.t0 != 0)
		return(fail("counter carry"));

	memset(dig, 0, sizeof(dig));
	if(mp_crypto_blake2b_init_key(&ctx, "key", 3, 64) != TRUE)
		return(fail("mac"));
	if(mp_crypto_blake2b_update(&ctx, "abc", 3) != TRUE || mp_crypto_blake2b_final(&ctx, dig) != TRUE)
		return(fail("mac"));
	{
		const mp_crypto_hash_algo_t *algo = mp_crypto_hash_find("BLAKE2B");
		mp_crypto_hash_t hash;
		uint8_t plain[64];

		if(!algo || algo->size != 64 || algo->block != 128)
			return(fail("hash find"));
		if(mp_crypto_blake2b("abc", 3, plain, 64) != TRUE)
			return(fail("hash ref"));
		memset(block, 0xa5, 64);
		if(mp_crypto_hash_init(&hash, "BLAKE2B") != TRUE)
			return(fail("hash init"));
		mp_crypto_hash_update(&hash, "abc", 3);
		if(mp_crypto_hash_digest(&hash, (uint8_t *)&hash) != 0)
			return(fail("hash digest overlaps context"));
		if(mp_crypto_hash_digest(&hash, block) != 64 || memcmp(block, plain, 64) != 0)
			return(fail("hash tag"));
		memset(block, 0xa5, 64);
		if(mp_crypto_hash_init(&hash, "BLAKE2B") != TRUE)
			return(fail("hash invalid update init"));
		mp_crypto_hash_update(&hash, NULL, 3);
		if(mp_crypto_hash_digest(&hash, block) != 0 || block[0] != 0xa5)
			return(fail("hash invalid update"));
	}
	if(mp_crypto_mac_init(&mac, "BLAKE2B", "key", 3) != TRUE)
		return(fail("mac init"));
	mp_crypto_mac_update(&mac, "abc", 3);
	if(mp_crypto_mac_final(&mac, (uint8_t *)&mac) != 0)
		return(fail("mac tag overlaps context"));
	if(mp_crypto_mac_final(&mac, block) != 64 || memcmp(block, dig, 64) != 0)
		return(fail("mac tag"));
	memset(block, 0xa5, 64);
	if(mp_crypto_mac_init(&mac, "BLAKE2B", "key", 3) != TRUE)
		return(fail("mac invalid update init"));
	mp_crypto_mac_update(&mac, NULL, 3);
	if(mp_crypto_mac_final(&mac, block) != 0 || block[0] != 0xa5)
		return(fail("mac invalid update"));
	if(mp_crypto_mac_init(&mac, "BLAKE2B", "key", 0) != FALSE)
		return(fail("mac zero"));
	if(mp_crypto_mac_init(&mac, "BLAKE2B", key, 65) != FALSE)
		return(fail("mac long"));
	if(mp_crypto_mac_init(&mac, "HMAC-BLAKE2B", "key", 3) != FALSE)
		return(fail("hmac"));
	if(mp_crypto_mac_init(&mac, "BLAKE2S", "key", 3) != TRUE)
		return(fail("s mac"));
	mp_crypto_mac_update(&mac, "abc", 3);
	mp_crypto_mac_update(&mac, NULL, 3);
	memset(block, 0xa5, 64);
	if(mp_crypto_mac_final(&mac, block) != 0 || block[0] != 0xa5)
		return(fail("s mac invalid update must not authenticate prefix"));

	for(i = 1; i <= 64; i++) {
		if(mp_crypto_blake2b_init(&ctx, i) != TRUE)
			return(fail("var"));
		if(mp_crypto_blake2b_final(&ctx, dig) != TRUE)
			return(fail("var"));
	}
#ifdef MP_CRYPTO_SCA
	{
		uint8_t k0[3], k1[3], m0[3], m1[3], s0[64], s1[64], held[64], pub[64];
		unsigned int n;
		static const uint8_t rawk[3] = { 'k', 'e', 'y' };

		if(mp_crypto_blake2b("abc", 3, pub, 64) != TRUE)
			return(fail("secret ref"));
		if(mp_crypto_blake2b_init_secret(&ctx, 64) != TRUE)
			return(fail("secret init"));
		if(mp_crypto_blake2b_update_secret(&ctx, "abc", 3) != TRUE || mp_crypto_blake2b_final(&ctx, dig) != TRUE)
			return(fail("secret final"));
		if(memcmp(dig, pub, 64) != 0)
			return(fail("secret domain"));
		if(mp_crypto_blake2b_init_secret(&ctx, 64) != TRUE)
			return(fail("secret shares"));
		m1[0] = 0x11; m1[1] = 0x22; m1[2] = 0x33;
		m0[0] = (uint8_t)('a' ^ m1[0]);
		m0[1] = (uint8_t)('b' ^ m1[1]);
		m0[2] = (uint8_t)('c' ^ m1[2]);
		if(mp_crypto_blake2b_update_secret(&ctx, ctx.block, 3) != FALSE
			|| mp_crypto_blake2b_update_shares(&ctx, m0, ctx.block, 3) != FALSE || ctx.used)
			return(fail("secret input overlaps context"));
		if(mp_crypto_blake2b_update_shares(&ctx, m0, m1, 3) != TRUE)
			return(fail("secret shares"));
		if(mp_crypto_blake2b_final_shares(&ctx, s0, s1) != TRUE)
			return(fail("secret shares"));
		for(n = 0; n < 64; n++)
			held[n] = (uint8_t)(s0[n] ^ s1[n]);
		if(memcmp(held, pub, 64) != 0)
			return(fail("secret shares"));
		k1[0] = 0x5a; k1[1] = 0x5b; k1[2] = 0x5c;
		k0[0] = (uint8_t)(rawk[0] ^ k1[0]);
		k0[1] = (uint8_t)(rawk[1] ^ k1[1]);
		k0[2] = (uint8_t)(rawk[2] ^ k1[2]);
		if(mp_crypto_blake2b_init_key(&ctx, rawk, 3, 64) != TRUE)
			return(fail("key shares"));
		if(mp_crypto_blake2b_update(&ctx, "abc", 3) != TRUE || mp_crypto_blake2b_final(&ctx, dig) != TRUE)
			return(fail("key shares"));
		if(mp_crypto_blake2b_init_key_shares(&ctx, k0, NULL, 3, 64) != FALSE)
			return(fail("key half"));
		if(mp_crypto_blake2b_init_key_shares(&ctx, ctx.block, k1, 3, 64) != FALSE || !ctx.dead)
			return(fail("key share overlaps context"));
		if(mp_crypto_blake2b_init_key_shares(&ctx, k0, k1, 3, 64) != TRUE)
			return(fail("key shares"));
		if(mp_crypto_blake2b_update_secret(&ctx, "abc", 3) != TRUE)
			return(fail("key shares"));
		memset(held, 0xa5, sizeof(held));
		if(mp_crypto_blake2b_final_shares(&ctx, held, held) != FALSE || held[0] != 0xa5)
			return(fail("overlap"));
		if(mp_crypto_blake2b_init_key_shares(&ctx, k0, k1, 3, 64) != TRUE)
			return(fail("partial overlap"));
		memset(block, 0xa5, sizeof(block));
		if(mp_crypto_blake2b_final_shares(&ctx, block + 1, block) != FALSE
			|| block[0] != 0xa5 || block[64] != 0xa5)
			return(fail("partial overlap"));
		if(mp_crypto_blake2b_init_key_shares(&ctx, k0, k1, 3, 64) != TRUE)
			return(fail("overlap"));
		if(mp_crypto_blake2b_update(&ctx, "abc", 3) != TRUE)
			return(fail("overlap"));
		if(mp_crypto_blake2b_final_shares(&ctx, s0, ctx.block) != FALSE || ctx.dead
			|| mp_crypto_blake2b_final_shares(&ctx, ctx.block, s1) != FALSE || ctx.dead)
			return(fail("share overlaps context"));
		if(mp_crypto_blake2b_final_shares(&ctx, s0, s1) != TRUE)
			return(fail("key shares"));
		for(n = 0; n < 64; n++)
			held[n] = (uint8_t)(s0[n] ^ s1[n]);
		if(memcmp(held, dig, 64) != 0)
			return(fail("key shares"));
		if(mp_crypto_blake2b_init(&ctx, 64) != TRUE)
			return(fail("public secret"));
		memset(held, 0xa5, sizeof(held));
		if(mp_crypto_blake2b_update_secret(&ctx, "abc", 3) != FALSE)
			return(fail("public secret"));
		if(mp_crypto_blake2b_final(&ctx, held) != FALSE || held[0] != 0xa5)
			return(fail("public secret"));
		test_mask_entropy_fail = 1;
		if(mp_crypto_blake2b_init_key(&ctx, rawk, 3, 64) != FALSE)
			return(fail("entropy init"));
		if(mp_crypto_blake2b_update(&ctx, "abc", 3) != FALSE)
			return(fail("entropy dead"));
		memset(held, 0xa5, sizeof(held));
		if(mp_crypto_blake2b_final(&ctx, held) != FALSE || held[0] != 0xa5)
			return(fail("entropy dead"));
		test_mask_entropy_fail = 0;
		if(mp_crypto_blake2b_init_key(&ctx, rawk, 3, 64) != TRUE)
			return(fail("entropy resume"));
		test_mask_entropy_fail = 1;
		if(mp_crypto_blake2b_update(&ctx, "abc", 3) != FALSE)
			return(fail("entropy absorb"));
		test_mask_entropy_fail = 0;
		if(mp_crypto_blake2b_update(&ctx, "abc", 3) != TRUE || mp_crypto_blake2b_final(&ctx, held) != TRUE)
			return(fail("entropy resume"));
		if(memcmp(held, dig, 64) != 0)
			return(fail("entropy retry changed digest"));
		if(mp_crypto_mac_init(&mac, "BLAKE2B", rawk, 3) != TRUE)
			return(fail("mac entropy init"));
		mp_crypto_mac_update(&mac, "abc", 3);
		test_mask_entropy_fail = 1;
		mp_crypto_mac_update(&mac, "def", 3);
		test_mask_entropy_fail = 0;
		memset(held, 0xa5, sizeof(held));
		if(mp_crypto_mac_final(&mac, held) != 0 || held[0] != 0xa5)
			return(fail("mac entropy must not authenticate prefix"));
		if(mp_crypto_mac_init(&mac, "BLAKE2S", rawk, 3) != TRUE)
			return(fail("s mac entropy init"));
		mp_crypto_mac_update(&mac, "abc", 3);
		test_mask_entropy_fail = 1;
		mp_crypto_mac_update(&mac, "def", 3);
		test_mask_entropy_fail = 0;
		if(mp_crypto_mac_final(&mac, held) != 0 || held[0] != 0xa5)
			return(fail("s mac entropy must not authenticate prefix"));
		if(mp_crypto_blake2b("abc", 3, pub, 64) != TRUE)
			return(fail("public still"));
	}
#endif
	return(0);
}
