/* Host run of the firmware Ascon-AEAD128 self-test. */
#include <stdio.h>
#include <stdarg.h>

#define SUPPORT_COMMON_CRYPTO_PERMUTATION_ASCON
#define SUPPORT_COMMON_CRYPTO_MODE_ASCON
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_SELFTEST_ASCON_AEAD
#include <mp.h>
#include <crypto/asconp.h>
#include <crypto/ascon_aead.h>
#include <crypto/selftest.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../permutation/ascon/asconp.c"
#include "../../mode/ascon/ascon_aead.c"
#include "../mode/ascon.c"

int main(void) {
	if(mp_crypto_selftest_ascon_aead() == YES)
		return(0);
	fprintf(stderr, "selftest ASCON_AEAD failed\n");
	return(1);
}
