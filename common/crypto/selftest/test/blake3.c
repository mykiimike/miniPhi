/* Host run of the BLAKE3 firmware known-answer check. */
#include <stdarg.h>
#include <stdio.h>

#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_MASK
#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE3
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_SELFTEST_BLAKE3

#include <mp.h>
#include <crypto/selftest.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../ct/ct.c"
#include "../../lock/lock.c"
#ifdef MP_CRYPTO_SCA
#include "../../mask/mask.c"
#endif
#include "../../hash/blake3/blake3.c"
#include "../hash/blake3.c"

int main(void) {
	if(mp_crypto_selftest_blake3() != YES || mp_crypto_selftest_blake3() != YES) {
		fprintf(stderr, "selftest BLAKE3 failed\n");
		return(1);
	}
	return(0);
}
