/* Host leakage test for keyed BLAKE2s. Not linked into the firmware.
 * Secret is the key (fixed versus random). The message is public and
 * drawn fresh in both classes. Unkeyed hashing is not a leakage target.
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

#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <tvla.h>
#include <crypto/blake2s.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../blake2s.c"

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
	uint8_t msg[16];
	uint8_t dig[32];
	mp_crypto_blake2s_t c;

	if(fixed)
		memcpy(key, fixedKey, 32);
	else
		_rnd(key, 32);
	_rnd(msg, 16);
	if(mp_crypto_blake2s_init_key(&c, key, 32) == TRUE) {
		if(mp_crypto_blake2s_update(&c, msg, 16) == TRUE)
			mp_crypto_blake2s_final(&c, dig);
	}
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(dig, sizeof(dig));
}

int main(void) {
	uint8_t key[32];

	srand(1);
	memset(key, 0x3c, sizeof(key));
	return(tvla_check("blake2s-key", _op, key, 80));
}
