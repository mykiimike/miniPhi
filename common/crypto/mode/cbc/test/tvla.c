/* Host leakage. Not linked into the firmware.
 * CBC encryption of one block, secret = key. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER
#define SUPPORT_COMMON_CRYPTO_CIPHER_AES
#define MP_CRYPTO_AES_BITS 128
#define SUPPORT_COMMON_CRYPTO_MODE
#define SUPPORT_COMMON_CRYPTO_MODE_CBC
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/aes.h>
#include <crypto/cipher.h>
#include <crypto/mode.h>
#include <tvla.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../cipher/aes/aes.c"
#include "../../../cipher/index.c"
#include "../../../ct/ct.c"
#include "../cbc.c"
#include "../../index.c"

static const uint8_t fixed_key[16] = {
	0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
	0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f
};

static void op(int fixed, void *ctx) {
	mp_crypto_cipher_t cipher;
	mp_crypto_cbc_t mode;
	uint8_t key[16], iv[16], pt[16], ct[16];
	unsigned int i;

	(void)ctx;
	if(fixed)
		memcpy(key, fixed_key, 16);
	else {
		for(i = 0; i < 16; i++)
			key[i] = (uint8_t)rand();
	}
	for(i = 0; i < 16; i++) {
		iv[i] = (uint8_t)rand();
		pt[i] = (uint8_t)rand();
	}
	if(mp_crypto_cipher_init(&cipher, "AES", key, 16) != TRUE)
		return;
	if(mp_crypto_cbc_encrypt_init(&mode, &cipher, iv, 16) != TRUE) {
		mp_crypto_cipher_free(&cipher);
		return;
	}
	mp_crypto_cbc_encrypt(&mode, pt, 16, ct);
	mp_crypto_cbc_free(&mode);
	mp_crypto_cipher_free(&cipher);
}

int main(void) {
	srand(1);
	return(tvla_check("cbc", op, NULL, 600) ? 1 : 0);
}
