/* Host leakage test. Not linked into the firmware.
 * One masked GF(256) multiply. A full signature is far past a minute.
 */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_UOV
#define MP_CRYPTO_UOV_SET Ip
#define MP_CRYPTO_UOV_DETERMINISTIC
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/uov.h>
#include <tvla.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../hash/shake/shake.c"
#include "../../../lock/lock.c"
#include "../uov.c"

static uint32_t tvla_rand(void) {
	static uint32_t x = 0xC0FFEEu;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	return(x);
}

static void op(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	uint8_t a[2], b[2], z[2];
	uint8_t secret = fixed ? 0x57 : (uint8_t)tvla_rand();
	uint8_t other = (uint8_t)tvla_rand();
	uint8_t mask = (uint8_t)tvla_rand();

	(void)ctx;
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	a[1] = mask;
	a[0] = (uint8_t)(secret ^ mask);
	b[1] = (uint8_t)tvla_rand();
	b[0] = (uint8_t)(other ^ b[1]);
	uov_mul_ss(&rng, z, a, b);
	MP_CRYPTO_MASK_PROBE(z[0]);
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(z, sizeof(z));
}

int main(void) {
	return(tvla_check("uov", op, NULL, 200));
}
