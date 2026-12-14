/* Host run of the on-device known answer. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE2
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_SELFTEST_BLAKE2B
#include <mp.h>
#include <crypto/blake2.h>
#include <crypto/selftest.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../hash/blake2/blake2b.c"
#include "../hash/blake2b.c"
int main(void) {
	if(mp_crypto_selftest_blake2b() != YES) {
		fprintf(stderr, "selftest BLAKE2B failed\n");
		return(1);
	}
	return(0);
}
