/* Real HMAC fuse path, no accelerator: the PIN call must fail and write nothing. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE2
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_KDF_ARGON2
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#include <mp.h>
#include <crypto/sha256.h>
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

#include "../../../hash/sha256/sha256.c"
#include "../../../hash/blake2/blake2s.c"
#include "../../../hash/blake2/blake2b.c"
#include "../../../hash/index.c"
#include "../../../mac/hmac/hmac.c"
#include "../argon2.c"

int main(void) {
	mp_crypto_argon2_param_t par;
	mp_crypto_argon2_policy_t pol;
	uint8_t ws[40 * 1024], tag[32];
	size_t bytes, align, i;
	const mp_crypto_fuse_t *fuse = (const mp_crypto_fuse_t *)(uintptr_t)1;

	memset(&par, 0, sizeof(par));
	par.m = 8;
	par.t = 1;
	par.p = 1;
	par.version = MP_CRYPTO_ARGON2_VERSION;
	par.type = MP_CRYPTO_ARGON2_ID;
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
	pol.pin_min = 4;
	pol.pin_max = 8;
	pol.password_min = 4;
	pol.password_max = 64;
	if(mp_crypto_argon2_workspace(&par, 32, &bytes, &align) != TRUE || bytes > sizeof(ws))
		return(1);
	memset(ws, 0xa5, bytes);
	memset(tag, 0xa5, sizeof(tag));
	if(mp_crypto_argon2_pin(&par, &pol, "1234", 4, "somesalt", 8, fuse, ws, bytes, tag, NULL, NULL) != FALSE)
		return(1);
	if(tag[0] != 0xa5)
		return(1);
	for(i = 0; i < bytes; i++) {
		if(ws[i] != 0xa5)
			return(1);
	}
	if(mp_crypto_argon2_pin(&par, &pol, "1234", 4, "somesalt", 8, NULL, ws, bytes, tag, NULL, NULL) != FALSE)
		return(1);
	memset(ws, 0xa5, bytes);
	memset(tag, 0xa5, sizeof(tag));
	if(mp_crypto_argon2_password(&par, &pol, "password", 8, "somesalt", 8, fuse, ws, bytes, tag, NULL, NULL) != FALSE)
		return(1);
	if(tag[0] != 0xa5)
		return(1);
	return(0);
}
