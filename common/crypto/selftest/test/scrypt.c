/* Host run of the scrypt known answer. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_KDF_PBKDF2
#define SUPPORT_COMMON_CRYPTO_KDF_SCRYPT
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_SELFTEST_SCRYPT
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/pbkdf2.h>
#include <crypto/scrypt.h>
#include <crypto/selftest.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../hash/sha256/sha256.c"
#include "../../hash/index.c"
#include "../../mac/hmac/hmac.c"
#include "../../kdf/pbkdf2/pbkdf2.c"
#include "../../kdf/scrypt/scrypt.c"
#include "../kdf/scrypt.c"
int main(void) {
	if(mp_crypto_selftest_scrypt() != YES) {
		fprintf(stderr, "selftest SCRYPT failed\n");
		return(1);
	}
	return(0);
}
