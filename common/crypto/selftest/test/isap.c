/* Host run of the firmware ISAP-A-128a self-test. */
#include <stdio.h>
#include <stdarg.h>

#define SUPPORT_COMMON_CRYPTO_PERMUTATION_ASCON
#define SUPPORT_COMMON_CRYPTO_MODE_ISAP
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_SELFTEST_ISAP
#include <mp.h>
#include <crypto/asconp.h>
#include <crypto/isap.h>
#include <crypto/selftest.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../permutation/ascon/asconp.c"
#include "../../mode/isap/isap.c"
#include "../mode/isap.c"

int main(void) {
	if(mp_crypto_selftest_isap() == YES)
		return(0);
	fprintf(stderr, "selftest ISAP failed\n");
	return(1);
}
