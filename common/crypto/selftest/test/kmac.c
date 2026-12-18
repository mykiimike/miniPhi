/* Host run of the on-device known answer. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_MAC_KMAC
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define SUPPORT_COMMON_CRYPTO_CT
#define MP_CRYPTO_SELFTEST_KMAC
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/kmac.h>
#include <crypto/selftest.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../hash/shake/shake.c"
#include "../../mac/kmac/kmac.c"
#include "../mac/kmac.c"
int main(void) {
	if(mp_crypto_selftest_kmac() != YES) {
		fprintf(stderr, "selftest KMAC failed\n");
		return(1);
	}
	return(0);
}
