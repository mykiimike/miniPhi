/* Host leakage test of one masked fBlaMka. Not a physical measurement.
 * Fixed versus random secret, public second input, fresh masks.
 * The opened-word control must be detected. One share must not.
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

#define SUPPORT_COMMON_CRYPTO_KDF_ARGON2
#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE2
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <tvla.h>
#include <crypto/blake2.h>
#include <crypto/argon2.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../hash/blake2/blake2b.c"
#include "../argon2.c"

static uint64_t _rnd64(void) {
	return(((uint64_t)rand() << 33) ^ ((uint64_t)rand() << 1) ^ (uint64_t)rand());
}

static void _f(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	uint64_t x[2], y[2], z[2], mx, my, sec, pub;

	(void)ctx;
	sec = fixed ? UINT64_C(1) : _rnd64();
	pub = _rnd64();
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	mx = ((uint64_t)mp_crypto_mask_word(&rng) << 32) | mp_crypto_mask_word(&rng);
	my = ((uint64_t)mp_crypto_mask_word(&rng) << 32) | mp_crypto_mask_word(&rng);
	x[0] = sec ^ mx;
	x[1] = mx;
	y[0] = pub ^ my;
	y[1] = my;
	_fblamka_m(&rng, z, x, y);
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(z, sizeof(z));
}

static void _leak(int fixed, void *ctx) {
	uint64_t sec = fixed ? UINT64_C(1) : _rnd64();

	(void)ctx;
	mp_crypto_mask_tvla_probe((uint32_t)sec);
}

static void _one(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	uint64_t x[2], sec = fixed ? UINT64_C(1) : _rnd64();

	(void)ctx;
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	x[1] = ((uint64_t)mp_crypto_mask_word(&rng) << 32) | mp_crypto_mask_word(&rng);
	x[0] = sec ^ x[1];
	mp_crypto_mask_tvla_probe((uint32_t)x[0]);
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(x, sizeof(x));
}

int main(void) {
	if(tvla_check("argon2-fblamka", _f, NULL, 80) != 0)
		return(1);
	if(tvla_check("argon2-open", _leak, NULL, 40) != 1)
		return(1);
	if(tvla_check("argon2-share", _one, NULL, 40) != 0)
		return(1);
	return(0);
}
