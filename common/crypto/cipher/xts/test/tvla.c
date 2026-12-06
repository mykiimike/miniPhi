/* Host leakage. Not linked into the firmware.
 * XTS-AES-128 of one block, secret = Key1 || Key2. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER_AES
#define SUPPORT_COMMON_CRYPTO_CIPHER_XTS
#define SUPPORT_COMMON_CRYPTO_CT
#define MP_CRYPTO_AES_BITS 128
#include <mp.h>
#include <crypto/aes.h>
#include <crypto/xts.h>
#include <tvla.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../aes/aes.c"
#include "../xts.c"

static const uint8_t fixed_key[32] = {
	0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
	0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
	0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
	0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f
};

static void op(int fixed, void *ctx) {
	mp_crypto_xts_t xts;
	uint8_t key[32], tw[16], pt[16], ct[16];
	unsigned int i;

	(void)ctx;
	if(fixed)
		memcpy(key, fixed_key, 32);
	else {
		for(i = 0; i < 32; i++)
			key[i] = (uint8_t)rand();
	}
	for(i = 0; i < 16; i++) {
		tw[i] = (uint8_t)rand();
		pt[i] = (uint8_t)rand();
	}
	if(mp_crypto_xts_init(&xts, key, 32) != TRUE)
		return;
	if(mp_crypto_xts_set_tweak(&xts, tw, 16) != TRUE) {
		mp_crypto_xts_free(&xts);
		return;
	}
	mp_crypto_xts_update(&xts, pt, 16, ct);
	mp_crypto_xts_free(&xts);
}

int main(void) {
	srand(1);
	return(tvla_check("xts-aes-128", op, NULL, 400) ? 1 : 0);
}
