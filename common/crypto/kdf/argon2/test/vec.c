/* Host vectors for Argon2. Not linked into the firmware. */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_KDF_ARGON2
#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE2
#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#include <mp.h>
#include <crypto/blake2.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/argon2.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

static int pin_fail;
static int pin_inits;
static unsigned pin_tn;
static uint8_t pin_transcript[512];

mp_ret_t mp_crypto_hmac_init_fuse(mp_crypto_hmac_t *ctx, const char *hash, const mp_crypto_fuse_t *fuse) {
	(void)hash;
	(void)fuse;
	mp_crypto_wipe(ctx, sizeof(*ctx));
	pin_inits++;
	if(pin_fail == pin_inits)
		return(FALSE);
	return(TRUE);
}

void mp_crypto_hmac_update(mp_crypto_hmac_t *ctx, const void *data, unsigned int size) {
	(void)ctx;
	if(pin_tn + size > sizeof(pin_transcript))
		size = (unsigned int)(sizeof(pin_transcript) - pin_tn);
	if(size && data) {
		memcpy(pin_transcript + pin_tn, data, size);
		pin_tn += size;
	}
}

unsigned int mp_crypto_hmac_final(mp_crypto_hmac_t *ctx, uint8_t *tag) {
	int pw = pin_tn && memmem(pin_transcript, pin_tn, "argon2.password", 15) != NULL;

	(void)ctx;
	memset(tag, pw ? 0x33 : (pin_inits == 1 ? 0x11 : 0x22), 32);
	mp_crypto_wipe(ctx, sizeof(*ctx));
	return(32);
}

void mp_crypto_hmac_free(mp_crypto_hmac_t *ctx) {
	mp_crypto_wipe(ctx, sizeof(*ctx));
}

#define MP_ARGON2_TEST_FAULT 1
int mp_crypto_argon2_test_fault;

#include "../../../hash/blake2/blake2b.c"
#include "../argon2.c"

static int fail(const char *what) {
	fprintf(stderr, "argon2 %s\n", what);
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

static mp_crypto_argon2_param_t P(uint32_t m, uint32_t t, uint32_t p, int type) {
	mp_crypto_argon2_param_t par;

	memset(&par, 0, sizeof(par));
	par.m = m;
	par.t = t;
	par.p = p;
	par.version = MP_CRYPTO_ARGON2_VERSION;
	par.type = type;
	return(par);
}

static int __attribute__((unused)) once(const char *name, mp_crypto_argon2_param_t par,
	const void *pwd, uint32_t plen, const void *salt, uint32_t slen,
	const void *secret, uint32_t klen, const void *ad, uint32_t xlen,
	uint32_t outlen, const char *hex) {
	uint8_t *ws, *tag, ref[128];
	size_t bytes, align, i;
	int rn;
	mp_crypto_argon2_ctx_t ctx = {0};
	mp_bool_t done;

	rn = unhex(ref, hex);
	if(rn != (int)outlen)
		return(fail("hex"));
	if(mp_crypto_argon2_workspace(&par, outlen, &bytes, &align) != TRUE || align != 8)
		return(fail(name));
	ws = malloc(bytes + 1);
	tag = malloc(outlen);
	if(!ws || !tag)
		return(fail("malloc"));
	memset(ws, 0xa5, bytes);
	memset(tag, 0xa5, outlen);
	if(mp_crypto_argon2(&par, pwd, plen, salt, slen, secret, klen, ad, xlen, ws + 1, bytes, tag, outlen, NULL, NULL) != TRUE) {
		free(ws);
		free(tag);
		return(fail(name));
	}
	if(memcmp(tag, ref, outlen) != 0) {
		free(ws);
		free(tag);
		return(fail(name));
	}
	for(i = 0; i < bytes; i++) {
		if(ws[1 + i] != 0) {
			free(ws);
			free(tag);
			return(fail("wipe"));
		}
	}
	memset(ws, 0xa5, bytes);
	memset(tag, 0xa5, outlen);
	if(mp_crypto_argon2_begin(&ctx, &par, pwd, plen, salt, slen, secret, klen, ad, xlen, ws, bytes, tag, outlen) != TRUE)
		return(fail("begin"));
	if(mp_crypto_argon2_begin(&ctx, &par, pwd, plen, salt, slen, secret, klen, ad, xlen, ws, bytes, tag, outlen) != FALSE
		|| mp_crypto_argon2_pump(&ctx, 3, NULL) != FALSE
		|| mp_crypto_argon2_pump(&ctx, 3, (mp_bool_t *)ws) != FALSE
		|| mp_crypto_argon2_pump(&ctx, 3, (mp_bool_t *)tag) != FALSE)
		return(fail("live context or aliased progress"));
	done = NO;
	while(done == NO) {
		if(mp_crypto_argon2_pump(&ctx, 3, &done) != TRUE) {
			free(ws);
			free(tag);
			return(fail("pump"));
		}
	}
	if(memcmp(tag, ref, outlen) != 0 || mp_crypto_argon2_pump(&ctx, 1, &done) != FALSE) {
		free(ws);
		free(tag);
		return(fail("pump tag"));
	}
	free(ws);
	free(tag);
	return(0);
}

static mp_ret_t stop_now(void *user, uint32_t done, uint32_t total) __attribute__((unused));
static mp_ret_t stop_now(void *user, uint32_t done, uint32_t total) {
	(void)user;
	(void)done;
	(void)total;
	return(FALSE);
}

static int untouched(const char *name, uint8_t *ws, size_t n, uint8_t *tag, uint32_t tn) {
	size_t i;

	for(i = 0; i < n; i++) {
		if(ws[i] != 0xa5)
			return(fail(name));
	}
	for(i = 0; i < tn; i++) {
		if(tag[i] != 0xa5)
			return(fail(name));
	}
	return(0);
}

int main(void) {
	mp_crypto_argon2_param_t par;
	uint8_t pwd[32], salt[16], secret[8], ad[12], tag[80], *ws;
	size_t bytes, align;
	char phc[180];
	mp_crypto_argon2_policy_t pol;
	static const mp_crypto_fuse_t *fuse = (const mp_crypto_fuse_t *)(uintptr_t)1;
	uint8_t pin_tag[32];

	memset(pwd, 0x01, sizeof(pwd));
	memset(salt, 0x02, sizeof(salt));
	memset(secret, 0x03, sizeof(secret));
	memset(ad, 0x04, sizeof(ad));
	par = P(32, 3, 4, MP_CRYPTO_ARGON2_D);
	if(once("rfc-d", par, pwd, 32, salt, 16, secret, 8, ad, 12, 32,
		"512b391b6f1162975371d30919734294f868e3be3984f3c1a13a4db9fabe4acb"))
		return(1);
	par.type = MP_CRYPTO_ARGON2_I;
	if(once("rfc-i", par, pwd, 32, salt, 16, secret, 8, ad, 12, 32,
		"c814d9d1dc7f37aa13f0d77f2494bda1c8de6b016dd388d29952a4c4672b6ce8"))
		return(1);
	par.type = MP_CRYPTO_ARGON2_ID;
	if(once("rfc-id", par, pwd, 32, salt, 16, secret, 8, ad, 12, 32,
		"0d640df58d78766c08c037a34a8b53c9d01ef0452d75b65eb52520e96b01e659"))
		return(1);

	par = P(19, 2, 1, MP_CRYPTO_ARGON2_ID);
	if(once("m19", par, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, 32,
		"7934537c5b3b8fd7d74467499736ea2d210a79c18e7b16e684c234a3e63465c1"))
		return(1);
	par.m = 16;
	if(once("m16", par, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, 32,
		"058202c0723cd88c24408ccac1cbf828dee63bcf3843a150ea364a1e0b4e1ff8"))
		return(1);
	par = P(32, 2, 2, MP_CRYPTO_ARGON2_I);
	if(once("out80", par, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, 80,
		"7b0ba93d8a2b7722ff6ce5a07a56a9e912adb44324e68d8ee89990331d193347f794ad76214027930bb56c06169c239ed81943951b1b6bd4f862454272e355e116766dec46e868e1a12b486919e12931"))
		return(1);
	par = P(8, 1, 1, MP_CRYPTO_ARGON2_I);
	if(once("min", par, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, 32,
		"cbf2bce47e6d23999626143fabc5db69164743ee000ddd3f8895a6f82cfb9a6e"))
		return(1);
	par = P(24, 2, 3, MP_CRYPTO_ARGON2_ID);
	if(once("p3", par, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, 32,
		"1d7eeb0e0fa6fde6ae17382903c6ee47a1e079140e9df2b4a00522ed45c7a365"))
		return(1);
	par = P(48, 3, 6, MP_CRYPTO_ARGON2_D);
	if(once("p6", par, "pwd", 3, "somesalt", 8, NULL, 0, NULL, 0, 32,
		"a364ab45b37590b14d2dda1a759c3063c5977b1d6e48e30d03fb9741f05e9d8f"))
		return(1);
	par = P(32, 4, 1, MP_CRYPTO_ARGON2_I);
	if(once("t4", par, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, 32,
		"8a548dbb3df3ac397f1e9af1bbe1001f9434a8c7c36be49742881a01990d7608"))
		return(1);
	/* libargon2, m'=1572, 131 blocks per segment: crosses the 128-address boundary. */
	par = P(1573, 2, 3, MP_CRYPTO_ARGON2_I);
	if(once("address counter", par, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, 32,
		"fe0c586cce0e171c2cd420776071291ee7e3422a8ac67413c12d2b28fde3d6ac"))
		return(1);
	par.type = MP_CRYPTO_ARGON2_ID;
	if(once("hybrid address counter", par, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, 32,
		"811069851e74b89d8ae40290f06f17c6416c2dc9aeea3bf766d8fa559dcc97b3"))
		return(1);

	par = P(16, 2, 1, MP_CRYPTO_ARGON2_ID);
	if(mp_crypto_argon2_workspace(&par, 32, &bytes, &align) != TRUE)
		return(fail("ws"));
	ws = malloc(bytes);
	if(!ws)
		return(fail("malloc"));
	memset(tag, 0xa5, 32);
	memset(ws, 0xa5, bytes);
	if(mp_crypto_argon2(&par, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, ws, bytes, tag, 32, NULL, NULL) != TRUE)
		return(fail("enc"));
	if(mp_crypto_argon2_phc_encode(&par, "somesalt", 8, tag, 32, phc, sizeof(phc)) == 0)
		return(fail("encode"));
	memset(ws, 0xa5, bytes);
	if(mp_crypto_argon2_phc_encode(&par, "somesalt", 8, ws, 32, (char *)ws, bytes) != 0
		|| untouched("encode alias", ws, bytes, tag, 0))
		return(1);
	if(strcmp(phc, "$argon2id$v=19$m=16,t=2,p=1$c29tZXNhbHQ$BYICwHI82IwkQIzKwcv4KN7mO884Q6FQ6jZKHgtOH/g") != 0)
		return(fail("phc text"));
	memset(&pol, 0, sizeof(pol));
	pol.m_min = 8;
	pol.m_max = 65536;
	pol.t_min = 1;
	pol.t_max = 8;
	pol.p_min = 1;
	pol.p_max = 8;
	pol.salt_min = 8;
	pol.salt_max = 32;
	pol.tag_min = 4;
	pol.tag_max = 64;
	pol.pin_min = 4;
	pol.pin_max = 32;
	{
		size_t pb, pa;
		uint8_t *pws;

		if(mp_crypto_argon2_phc_workspace(&pol, &pb, &pa) != TRUE)
			return(fail("phc ws"));
		pws = malloc(pb);
		if(!pws)
			return(fail("malloc"));
		memset(pws, 0xa5, pb);
		if(mp_crypto_argon2_phc_verify(&pol, "password", 8, phc, strlen(phc), pws, pb, NULL, NULL) != TRUE)
			return(fail("verify"));
		if(mp_crypto_argon2_phc_verify(NULL, "password", 8, phc, strlen(phc), pws, pb, NULL, NULL) != FALSE)
			return(fail("null policy"));
		memset(pws, 0xa5, pb);
		pol.types = 1u << MP_CRYPTO_ARGON2_I;
		if(mp_crypto_argon2_phc_verify(&pol, "password", 8, phc, strlen(phc), pws, pb, NULL, NULL) != FALSE
			|| untouched("PHC variant policy", pws, pb, tag, 0))
			return(1);
		pol.types = 1u << MP_CRYPTO_ARGON2_ID;
		if(mp_crypto_argon2_phc_verify(&pol, "password", 8, phc, strlen(phc) - 1, pws, pb, NULL, NULL) != FALSE)
			return(fail("truncated"));
		if(untouched("truncated ws", pws, pb, pws, 0))
			return(1);
		if(mp_crypto_argon2_phc_verify(&pol, "password", 8,
			"$argon2id$v=19$m=016,t=2,p=1$c29tZXNhbHQ$BYICwHI82IwkQIzKwcv4KN7mO884Q6FQ6jZKHgtOH/g",
			strlen("$argon2id$v=19$m=016,t=2,p=1$c29tZXNhbHQ$BYICwHI82IwkQIzKwcv4KN7mO884Q6FQ6jZKHgtOH/g"),
			pws, pb, NULL, NULL) != FALSE)
			return(fail("leading zero"));
		if(mp_crypto_argon2_phc_verify(&pol, "password", 8,
			"$argon2id$v=19$m=16,t=2,p=1$c29tZXNhbHQ=$BYICwHI82IwkQIzKwcv4KN7mO884Q6FQ6jZKHgtOH/g",
			strlen("$argon2id$v=19$m=16,t=2,p=1$c29tZXNhbHQ=$BYICwHI82IwkQIzKwcv4KN7mO884Q6FQ6jZKHgtOH/g"),
			pws, pb, NULL, NULL) != FALSE)
			return(fail("pad"));
		if(mp_crypto_argon2_phc_verify(&pol, "password", 8, phc, strlen(phc), pws, pb, NULL, NULL) != TRUE)
			return(fail("verify2"));
		/* Bit 2 of the last sextet stays inside the canonical unused-bit mask. */
		phc[strlen(phc) - 1] ^= 4;
		memset(pws, 0xa5, pb);
		if(mp_crypto_argon2_phc_verify(&pol, "password", 8, phc, strlen(phc), pws, pb, NULL, NULL) != FALSE)
			return(fail("mismatch"));
		{
			size_t i, z = 0;

			for(i = 0; i < pb; i++)
				z |= pws[i];
			if(z)
				return(fail("mismatch wipe"));
		}
		free(pws);
	}
	free(ws);

	par = P(8, 1, 1, MP_CRYPTO_ARGON2_I);
	if(mp_crypto_argon2_workspace(&par, 32, &bytes, &align) != TRUE)
		return(fail("ws2"));
	ws = malloc(bytes);
	memset(ws, 0xa5, bytes);
	memset(tag, 0xa5, 32);
	if(mp_crypto_argon2(&par, "password", 8, "somesalt", 7, NULL, 0, NULL, 0, ws, bytes, tag, 32, NULL, NULL) != FALSE)
		return(fail("short salt"));
	if(untouched("short salt", ws, bytes, tag, 32))
		return(1);
	if(mp_crypto_argon2(&par, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, ws, bytes, tag, 3, NULL, NULL) != FALSE)
		return(fail("short tag"));
	if(untouched("short tag", ws, bytes, tag, 32))
		return(1);
	par.type = 9;
	if(mp_crypto_argon2(&par, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, ws, bytes, tag, 32, NULL, NULL) != FALSE)
		return(fail("type"));
	if(untouched("type", ws, bytes, tag, 32))
		return(1);
	par = P(8, 1, 1, MP_CRYPTO_ARGON2_I);
	if(mp_crypto_argon2(&par, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, ws, bytes, ws, 32, NULL, NULL) != FALSE)
		return(fail("overlap"));
	if(ws[0] != 0xa5)
		return(fail("overlap wrote"));
	memset(tag, 0xa5, 32);
	if(mp_crypto_argon2(&par, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, ws, bytes, tag, 32, stop_now, NULL) != FALSE)
		return(fail("cancel"));
	if(tag[0] != 0xa5)
		return(fail("cancel tag"));
	{
		size_t i, z = 0;

		for(i = 0; i < bytes; i++)
			z |= ws[i];
		if(z)
			return(fail("cancel wipe"));
	}
	if(mp_crypto_argon2_workspace(NULL, 32, &bytes, &align) != FALSE)
		return(fail("null param"));
	par.m = 7;
	if(mp_crypto_argon2_workspace(&par, 32, &bytes, &align) != FALSE)
		return(fail("m"));
	if(mp_crypto_argon2_phc_encode(&par, "somesalt", 8, tag, 32, phc, sizeof(phc)) != 0)
		return(fail("encode bad"));

	par = P(8, 1, 1, MP_CRYPTO_ARGON2_ID);
	if(mp_crypto_argon2_workspace(&par, 32, &bytes, &align) != TRUE)
		return(fail("pin ws"));
	ws = realloc(ws, bytes);
	memset(ws, 0xa5, bytes);
	memset(pin_tag, 0xa5, sizeof(pin_tag));
	pin_fail = 1;
	pin_inits = 0;
	if(mp_crypto_argon2_pin(&par, &pol, "1234", 4, "somesalt", 8, fuse, ws, bytes, pin_tag, NULL, NULL) != FALSE)
		return(fail("pin fail"));
	if(untouched("pin fail", ws, bytes, pin_tag, 32))
		return(1);
	pin_fail = 0;
	pin_inits = 0;
	pin_tn = 0;
	memset(pin_transcript, 0, sizeof(pin_transcript));
	if(mp_crypto_argon2_pin(&par, &pol, "1234", 4, "somesalt", 8, fuse, ws, bytes, pin_tag, NULL, NULL) != TRUE)
		return(fail("pin"));
	if(pin_inits != 2 || pin_tag[0] != 0x22)
		return(fail("pin tag"));
	if(!memmem(pin_transcript, pin_tn, "miniPhi.argon2.pin.k.v1", 22)
		|| !memmem(pin_transcript, pin_tn, "1234", 4)
		|| !memmem(pin_transcript, pin_tn, "miniPhi.argon2.pin.v.v1", 22))
		return(fail("pin transcript"));
	pin_inits = 0;
	if(mp_crypto_argon2_pin_verify(&par, &pol, "1234", 4, "somesalt", 8, fuse, ws, bytes, pin_tag, NULL, NULL) != TRUE)
		return(fail("pin verify"));
	{
		uint8_t pw_tag[32], saved[32];

		memcpy(saved, pin_tag, 32);
		pol.password_min = 4;
		pol.password_max = 32;
		pin_inits = 0;
		pin_tn = 0;
		pin_fail = 0;
		memset(pin_transcript, 0, sizeof(pin_transcript));
		memset(pw_tag, 0xa5, sizeof(pw_tag));
		if(mp_crypto_argon2_password(&par, &pol, "1234", 4, "somesalt", 8, fuse, ws, bytes, pw_tag, NULL, NULL) != TRUE)
			return(fail("password"));
		if(pw_tag[0] != 0x33)
			return(fail("password tag"));
		if(!memmem(pin_transcript, pin_tn, "miniPhi.argon2.password.k.v1", 28)
			|| !memmem(pin_transcript, pin_tn, "miniPhi.argon2.password.v.v1", 28))
			return(fail("password transcript"));
		pin_inits = 0;
		pin_tn = 0;
		memset(pin_transcript, 0, sizeof(pin_transcript));
		if(mp_crypto_argon2_pin_verify(&par, &pol, "1234", 4, "somesalt", 8, fuse, ws, bytes, pw_tag, NULL, NULL) != FALSE)
			return(fail("pin accepts password record"));
		pin_inits = 0;
		pin_tn = 0;
		memset(pin_transcript, 0, sizeof(pin_transcript));
		if(mp_crypto_argon2_password_verify(&par, &pol, "1234", 4, "somesalt", 8, fuse, ws, bytes, saved, NULL, NULL) != FALSE)
			return(fail("password accepts pin record"));
		pin_inits = 0;
		pin_tn = 0;
		memset(pin_transcript, 0, sizeof(pin_transcript));
		if(mp_crypto_argon2_password_verify(&par, &pol, "1234", 4, "somesalt", 8, fuse, ws, bytes, pw_tag, NULL, NULL) != TRUE)
			return(fail("password verify"));
		pin_inits = 0;
		pin_tn = 0;
		memset(pin_transcript, 0, sizeof(pin_transcript));
		pw_tag[0] ^= 1;
		if(mp_crypto_argon2_password_verify(&par, &pol, "1234", 4, "somesalt", 8, fuse, ws, bytes, pw_tag, NULL, NULL) != FALSE)
			return(fail("password verify mismatch"));
		memcpy(pin_tag, saved, 32);
	}
	{
		mp_crypto_argon2_param_t tiny = P(8, 1, 1, MP_CRYPTO_ARGON2_I);
		size_t tb, ta;
		uint8_t *tws, ttag[32];

		if(mp_crypto_argon2_workspace(&tiny, 32, &tb, &ta) != TRUE)
			return(fail("fault ws"));
		tws = malloc(tb);
		if(!tws)
			return(fail("malloc"));
		memset(tws, 0xa5, tb);
		memset(ttag, 0xa5, sizeof(ttag));
		mp_crypto_argon2_test_fault = _FAULT_BLOCKS;
		if(mp_crypto_argon2(&tiny, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, tws, tb, ttag, 32, NULL, NULL) != FALSE
			|| ttag[0] != 0xa5)
			return(fail("skipped blocks"));
		mp_crypto_argon2_test_fault = 0;
		memset(&pol, 0, sizeof(pol));
		pol.m_min = 8;
		pol.m_max = 32;
		pol.t_min = 1;
		pol.t_max = 2;
		pol.p_min = 1;
		pol.p_max = 1;
		pol.salt_min = 8;
		pol.salt_max = 16;
		pol.tag_min = 4;
		pol.tag_max = 32;
		pol.types = 1u << MP_CRYPTO_ARGON2_I;
		if(mp_crypto_argon2(&tiny, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, tws, tb, ttag, 32, NULL, NULL) != TRUE)
			return(fail("fault restore"));
		{
			char enc[160];
			size_t pb, pa;
			uint8_t *pws;

			if(mp_crypto_argon2_phc_encode(&tiny, "somesalt", 8, ttag, 32, enc, sizeof(enc)) == 0)
				return(fail("fault encode"));
			if(mp_crypto_argon2_phc_workspace(&pol, &pb, &pa) != TRUE)
				return(fail("fault phc ws"));
			pws = malloc(pb);
			if(!pws)
				return(fail("malloc"));
			mp_crypto_argon2_test_fault = _FAULT_CMP;
			if(mp_crypto_argon2_phc_verify(&pol, "wrong", 5, enc, strlen(enc), pws, pb, NULL, NULL) != FALSE)
				return(fail("corrupted compare"));
			mp_crypto_argon2_test_fault = 0;
			if(mp_crypto_argon2_phc_verify(&pol, "password", 8, enc, strlen(enc), pws, pb, NULL, NULL) != TRUE)
				return(fail("compare restore"));
			free(pws);
		}
#ifdef MP_CRYPTO_SCA
		{
		mp_crypto_argon2_ctx_t tctx = {0};
		mp_bool_t done = NO;

		memset(tws, 0xa5, tb);
		memset(ttag, 0xa5, sizeof(ttag));
		if(mp_crypto_argon2_begin(&tctx, &tiny, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, tws, tb, ttag, 32) != TRUE)
			return(fail("entropy begin"));
		test_mask_entropy_fail = 1;
		if(mp_crypto_argon2_pump(&tctx, 0, &done) != FALSE)
			return(fail("entropy pump"));
		test_mask_entropy_fail = 0;
		{
			size_t i, z = 0;

			for(i = 0; i < sizeof(ttag); i++)
				z |= ttag[i];
			for(i = 0; i < tb; i++)
				z |= tws[i];
			if(z || tctx.live)
				return(fail("entropy wipe"));
		}
		{
			uint8_t *a = malloc(32), *b = malloc(32);
			unsigned int i;

			if(!a || !b)
				return(fail("malloc"));
			memset(a, 0xa5, 32);
			memset(b, 0xa5, 32);
			if(mp_crypto_argon2_shares(&tiny, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, tws, tb, a, a, 32, NULL, NULL) != FALSE
				|| a[0] != 0xa5)
				return(fail("shares overlap"));
			if(mp_crypto_argon2_shares(&tiny, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, tws, tb, a, b, 32, NULL, NULL) != TRUE)
				return(fail("shares"));
			for(i = 0; i < 32; i++)
				a[i] ^= b[i];
			if(memcmp(a, ttag, 32) == 0)
				return(fail("shares match cleared tag"));
			/* ttag is still 0xa5. Recompute the known tag into ttag and compare. */
			if(mp_crypto_argon2(&tiny, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, tws, tb, ttag, 32, NULL, NULL) != TRUE)
				return(fail("shares ref"));
			for(i = 0; i < 32; i++)
				a[i] ^= b[i];
			for(i = 0; i < 32; i++)
				a[i] ^= b[i];
			if(memcmp(a, ttag, 32) != 0)
				return(fail("shares xor"));
			free(a);
			free(b);
		}
		}
#endif
		free(tws);
	}
	memset(&pol, 0, sizeof(pol));
	pol.m_min = 8;
	pol.m_max = 65536;
	pol.t_min = 1;
	pol.t_max = 8;
	pol.p_min = 1;
	pol.p_max = 8;
	pol.salt_min = 8;
	pol.salt_max = 32;
	pol.tag_min = 4;
	pol.tag_max = 64;
	pol.pin_min = 4;
	pol.pin_max = 32;
	pol.password_min = 4;
	pol.password_max = 32;
	pin_inits = 0;
	pin_tag[31] ^= 1;
	if(mp_crypto_argon2_pin_verify(&par, &pol, "1234", 4, "somesalt", 8, fuse, ws, bytes, pin_tag, NULL, NULL) != FALSE)
		return(fail("pin verify mismatch"));
	pin_inits = 0;
	pin_fail = 2;
	memset(pin_tag, 0xa5, sizeof(pin_tag));
	if(mp_crypto_argon2_pin(&par, &pol, "1234", 4, "somesalt", 8, fuse, ws, bytes, pin_tag, NULL, NULL) != FALSE
		|| pin_inits != 2 || pin_tag[0] != 0xa5 || pin_tag[31] != 0xa5)
		return(fail("pin late fuse failure"));
	free(ws);
	return(0);
}
