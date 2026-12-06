/* Host leakage test. Not linked into the firmware.
 * ML-DSA-44 masked steps: c*s1 + y, decompose, norm checks.
 * A full signature's probe trace is far past 60 s, so this program
 * feeds those steps the secret (fixed or fresh) and a public part
 * drawn again on every run. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_MLDSA
#define MP_CRYPTO_MLDSA_LEVEL 2
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/ct.h>
#include <crypto/mldsa.h>
#include <tvla.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../ct/ct.c"
#include "../../../hash/shake/shake.c"
#include "../../../lock/lock.c"
#include "../mldsa.c"

#define _TVLA_N 16

static uint32_t tvla_rand(void) {
	static uint32_t x = 0xC0FFEEu;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	return(x);
}

static void op(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	static int32_t secret_fixed[MP_CRYPTO_MLDSA_N];
	static int ready;
	uint32_t s0[MP_CRYPTO_MLDSA_N], s1[MP_CRYPTO_MLDSA_N];
	uint32_t y0[MP_CRYPTO_MLDSA_N], y1[MP_CRYPTO_MLDSA_N];
	uint32_t chat[MP_CRYPTO_MLDSA_N];
	uint32_t z0[MP_CRYPTO_MLDSA_N], z1[MP_CRYPTO_MLDSA_N];
	uint32_t bad[2];
	unsigned int n;
	volatile uint32_t sink = 0;

	(void)ctx;
	if(!ready) {
		for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
			secret_fixed[n] = (int32_t)(n % (2u * MP_CRYPTO_MLDSA_ETA + 1u)) - (int32_t)MP_CRYPTO_MLDSA_ETA;
		ready = 1;
	}
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	for(n = 0; n < MP_CRYPTO_MLDSA_N; n++) {
		int32_t sec = fixed ? secret_fixed[n]
			: (int32_t)(tvla_rand() % (2u * MP_CRYPTO_MLDSA_ETA + 1u)) - (int32_t)MP_CRYPTO_MLDSA_ETA;
		int32_t y = (int32_t)(tvla_rand() % (2u * MP_CRYPTO_MLDSA_GAMMA1)) - ((int32_t)MP_CRYPTO_MLDSA_GAMMA1 - 1);
		int32_t c = (int32_t)(tvla_rand() % 3u) - 1;

		s0[n] = (uint32_t)sec;
		y0[n] = (uint32_t)y;
		chat[n] = _modq_i(c);
	}
	_sca_arith_from_centered(&rng, s0, s1, MP_CRYPTO_MLDSA_N);
	_sca_arith_from_centered(&rng, y0, y1, MP_CRYPTO_MLDSA_N);
	_ntt(s0);
	_ntt(s1);
	_ntt(chat);
	_sca_mul_intt(z0, z1, chat, s0, s1);
	bad[0] = 0;
	bad[1] = 0;
	for(n = 0; n < MP_CRYPTO_MLDSA_N; n++) {
		z0[n] = mp_ct_barrier(_addmod(z0[n], y0[n]));
		z1[n] = mp_ct_barrier(_addmod(z1[n], y1[n]));
		MP_CRYPTO_MASK_PROBE(z0[n]);
	}
	for(n = 0; n < _TVLA_N; n++) {
		uint32_t w0, w1, h[2], low[2];
		uint32_t wr;

		_sca_mod_exceed(&rng, bad, z0[n], z1[n], (uint32_t)(MP_CRYPTO_MLDSA_GAMMA1 - MP_CRYPTO_MLDSA_BETA));
		wr = fixed ? (uint32_t)((n * 7919u) % (uint32_t)MP_CRYPTO_MLDSA_Q)
			: (tvla_rand() % (uint32_t)MP_CRYPTO_MLDSA_Q);
		w1 = _sca_uniform_q(&rng);
		w0 = _submod(wr, w1);
		_sca_high(&rng, h, w0, w1);
		sink ^= h[0];
		_sca_low(&rng, low, w0, w1);
		_sca_abs_exceed(&rng, bad, low, (uint32_t)(MP_CRYPTO_MLDSA_GAMMA2 - MP_CRYPTO_MLDSA_BETA));
		mp_crypto_wipe(h, sizeof(h));
		mp_crypto_wipe(low, sizeof(low));
	}
	sink ^= (bad[0] ^ bad[1]) & 1u;
	for(n = 0; n < _TVLA_N; n++) {
		uint32_t wr = fixed ? (uint32_t)((n * 7919u) % (uint32_t)MP_CRYPTO_MLDSA_Q)
			: (tvla_rand() % (uint32_t)MP_CRYPTO_MLDSA_Q);
		uint32_t a1 = _sca_uniform_q(&rng);
		uint32_t a0 = _submod(wr, a1);
		uint32_t t1, t0s[2];
		uint32_t nb = fixed ? (n & 15u) : (tvla_rand() & 15u);
		uint32_t nib[2], z[2];

		_sca_power2round(&rng, &t1, t0s, a0, a1);
		sink ^= t1;
		nib[1] = tvla_rand() & 15u;
		nib[0] = nb ^ nib[1];
		sink ^= _sca_eta(&rng, z, nib);
		mp_crypto_wipe(t0s, sizeof(t0s));
		mp_crypto_wipe(z, sizeof(z));
	}
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(y0, sizeof(y0));
	mp_crypto_wipe(y1, sizeof(y1));
	mp_crypto_wipe(z0, sizeof(z0));
	mp_crypto_wipe(z1, sizeof(z1));
	(void)sink;
}

int main(void) {
	/* 200 runs stay well under a minute; 16 coefficients of decompose and the norm */
	return(tvla_check("mldsa", op, NULL, 200));
}
