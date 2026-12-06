/* Fixed-vs-random leakage of the masked product and one Reed-Muller block.
 * The secret is the vector y. The ciphertext polynomial u is fresh in both
 * classes. Shares of y are re-drawn with host randomness on every run.
 */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_KEM_HQC
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <tvla.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/hqc.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include <crypto/ct.h>
#include "../../../ct/ct.c"
#include "../../../hash/shake/shake.c"
#include "../../../lock/lock.c"
#include "../hqc.c"

static uint64_t _yfixed[_NW];

static uint64_t _host64(void) {
	return(((uint64_t)(uint32_t)rand() << 32) | (uint32_t)rand());
}

static void _op(int fixed, void *ctx) {
	uint64_t y[_NW], y0[_NW], y1[_NW], u[_NW];
	unsigned i;

	(void)ctx;
	for(i = 0; i < _NW; i++) {
		y[i] = fixed ? _yfixed[i] : _host64();
		u[i] = _host64();
	}
	y[_NW - 1] &= (uint64_t)_RED;
	u[_NW - 1] &= (uint64_t)_RED;
	for(i = 0; i < _NW; i++) {
		uint64_t mask = _host64();

		y0[i] = y[i] ^ mask;
		y1[i] = mask;
	}
	y0[_NW - 1] &= (uint64_t)_RED;
	y1[_NW - 1] &= (uint64_t)_RED;
	_sca_leak_step(u, y0, y1);
}

int main(void) {
	unsigned i;

	srand(1);
	for(i = 0; i < _NW; i++)
		_yfixed[i] = _host64();
	_yfixed[_NW - 1] &= (uint64_t)_RED;
	return(tvla_check("hqc-mul-rm", _op, 0, 400));
}
