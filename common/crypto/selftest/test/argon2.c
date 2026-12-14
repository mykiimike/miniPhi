/* Host run of the opt-in Argon2 known answer. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE2
#define SUPPORT_COMMON_CRYPTO_KDF_ARGON2
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_SELFTEST_ARGON2
#include <mp.h>
#include <crypto/blake2.h>
#include <crypto/argon2.h>
#include <crypto/selftest.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../hash/blake2/blake2b.c"
#include "../../kdf/argon2/argon2.c"
#include "../kdf/argon2.c"
int main(void) {
	if(mp_crypto_selftest_argon2() != YES) {
		fprintf(stderr, "selftest ARGON2 failed\n");
		return(1);
	}
	return(0);
}
