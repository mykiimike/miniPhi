/* Host leakage test for ChaCha20. Not linked into the firmware.
 * Secret is the key (fixed versus random). Nonce and plaintext are public
 * and drawn fresh in both classes. One 64-byte block, counter 1.
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#ifndef MP_CRYPTO_SCA
#define MP_CRYPTO_SCA 1
#endif
#ifndef MP_CRYPTO_MASK_TVLA
#define MP_CRYPTO_MASK_TVLA 1
#endif

#define SUPPORT_COMMON_CRYPTO_CIPHER_CHACHA20
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <tvla.h>
#include <crypto/chacha20.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../chacha20.c"

static uint32_t _rnd32(void) {
	return(((uint32_t)rand() << 1) ^ (uint32_t)rand());
}

static void _rnd(uint8_t *p, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)_rnd32();
}

static void _op(int fixed, void *ctx) {
	const uint8_t *fixedKey = ctx;
	uint8_t key[32];
	uint8_t nonce[12];
	uint8_t pt[64];
	uint8_t ct[64];
	mp_crypto_chacha20_t c;

	if(fixed)
		memcpy(key, fixedKey, 32);
	else
		_rnd(key, 32);
	_rnd(nonce, 12);
	_rnd(pt, 64);
	if(mp_crypto_chacha20_init(&c, key, 32) == TRUE) {
		mp_crypto_chacha20_set_nonce(&c, nonce, 12);
		mp_crypto_chacha20_set_counter(&c, 1);
		mp_crypto_chacha20_update_block(&c, pt, 64, ct);
		mp_crypto_chacha20_free(&c);
	}
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(ct, sizeof(ct));
}

int main(void) {
	uint8_t key[32];

	srand(1);
	memset(key, 0x3c, sizeof(key));
	return(tvla_check("chacha20", _op, key, 100));
}
