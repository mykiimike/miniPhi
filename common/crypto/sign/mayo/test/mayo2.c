/* Host vectors. Not linked into the firmware. MAYO_2. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_MAYO
#define SUPPORT_COMMON_CRYPTO_RNG
#define MP_CRYPTO_MAYO_SET 2
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/ct.h>
#include <crypto/mayo.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../ct/ct.c"
#include "../../../hash/shake/shake.c"
#include "../../../lock/lock.c"
#include "../mayo.c"
#include "../kat.h"
#include "katrun.h"

int main(void) {
	if(kat_run(1))
		return(1);
	return(0);
}
