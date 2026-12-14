/* Host leakage test for masked BLAKE2b. Not linked into the firmware.
 * Keyed: the key is fixed versus random and the message is public.
 * Shared: both key shares and the message shares are the secret.
 * Unkeyed public hashing is not a leakage target.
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

#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE2
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <tvla.h>
#include <crypto/blake2.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../blake2b.c"

static uint32_t _rnd32(void) {
	return(((uint32_t)rand() << 1) ^ (uint32_t)rand());
}

static void _rnd(uint8_t *p, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)_rnd32();
}

static void _keyed(int fixed, void *ctx) {
	const uint8_t *fixedKey = ctx;
	uint8_t key[64];
	uint8_t msg[16];
	uint8_t dig[64];
	mp_crypto_blake2b_t c;

	if(fixed)
		memcpy(key, fixedKey, 64);
	else
		_rnd(key, 64);
	_rnd(msg, 16);
	if(mp_crypto_blake2b_init_key(&c, key, 64, 64) == TRUE) {
		if(mp_crypto_blake2b_update(&c, msg, 16) == TRUE)
			mp_crypto_blake2b_final(&c, dig);
	}
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(dig, sizeof(dig));
}

static void _shared(int fixed, void *ctx) {
	const uint8_t *fixedKey = ctx;
	uint8_t key[64], k0[64], k1[64];
	uint8_t msg[16], m0[16], m1[16];
	uint8_t d0[64], d1[64];
	mp_crypto_blake2b_t c;
	unsigned int i;

	if(fixed)
		memcpy(key, fixedKey, 64);
	else
		_rnd(key, 64);
	_rnd(k1, 64);
	_rnd(msg, 16);
	_rnd(m1, 16);
	for(i = 0; i < 64; i++)
		k0[i] = (uint8_t)(key[i] ^ k1[i]);
	for(i = 0; i < 16; i++)
		m0[i] = (uint8_t)(msg[i] ^ m1[i]);
	if(mp_crypto_blake2b_init_key_shares(&c, k0, k1, 64, 64) == TRUE) {
		if(mp_crypto_blake2b_update_shares(&c, m0, m1, 16) == TRUE)
			mp_crypto_blake2b_final_shares(&c, d0, d1);
	}
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(k0, sizeof(k0));
	mp_crypto_wipe(k1, sizeof(k1));
	mp_crypto_wipe(m0, sizeof(m0));
	mp_crypto_wipe(m1, sizeof(m1));
	mp_crypto_wipe(d0, sizeof(d0));
	mp_crypto_wipe(d1, sizeof(d1));
}

int main(void) {
	uint8_t key[64];

	srand(1);
	memset(key, 0x3c, sizeof(key));
	if(tvla_check("blake2b-key", _keyed, key, 80))
		return(1);
	if(tvla_check("blake2b-shares", _shared, key, 80))
		return(1);
	return(0);
}
