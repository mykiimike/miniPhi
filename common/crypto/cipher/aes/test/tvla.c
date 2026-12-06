/* Host leakage. Not linked into the firmware.
 * AES-128 encryption, secret = key, fixed versus random, random plaintext. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER_AES
#define SUPPORT_COMMON_CRYPTO_CT
#define MP_CRYPTO_AES_BITS 128
#include <mp.h>
#include <crypto/aes.h>
#include <tvla.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../aes.c"

static const uint8_t fixed_key[16] = {
	0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
	0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f
};

static void op(int fixed, void *ctx) {
	mp_crypto_aes_t aes;
	uint8_t key[16], pt[16], ct[16];
	unsigned int i;

	(void)ctx;
	if(fixed)
		memcpy(key, fixed_key, 16);
	else {
		for(i = 0; i < 16; i++)
			key[i] = (uint8_t)rand();
	}
	for(i = 0; i < 16; i++)
		pt[i] = (uint8_t)rand();
	if(mp_crypto_aes_init(&aes, key, 16) != TRUE)
		return;
	mp_crypto_aes_update_block(&aes, pt, 16, ct);
	mp_crypto_aes_free(&aes);
}

int main(void) {
	srand(1);
	return(tvla_check("aes-128", op, NULL, 1000) ? 1 : 0);
}
