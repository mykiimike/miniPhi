/* Host leakage test. Not linked into the firmware.
 * Secret: the decapsulation key's s_hat and z. Fixed class reuses one key.
 * Random class redraws those shares and keeps the same encapsulation key,
 * so the hash check still passes. The ciphertext is fresh in both classes.
 * ML-KEM-512 only: a masked decapsulation is too slow to cover 768 and 1024
 * inside a minute.
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_KEM_MLKEM
#define MP_CRYPTO_MLKEM_LEVEL 512
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/ct.h>
#include <crypto/mlkem.h>
#include <tvla.h>

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include "../../../hash/shake/shake.c"
#include "../../../lock/lock.c"
#include "../../../ct/ct.c"
#include "../mlkem.c"

static void _enc12(uint8_t *out, const uint16_t *a) {
	uint32_t acc = 0;
	int bits = 0, o = 0, i;

	for(i = 0; i < MP_CRYPTO_MLKEM_N; i++) {
		acc |= (uint32_t)a[i] << bits;
		bits += 12;
		while(bits >= 8) {
			out[o++] = (uint8_t)acc;
			acc >>= 8;
			bits -= 8;
		}
	}
}

static uint16_t _coeff(void) {
	uint16_t c;

	do
		c = (uint16_t)(rand() & 4095);
	while(c >= 3329);
	return(c);
}

/* New arithmetic shares of s_hat and new Boolean shares of z. ek and H(ek) stay. */
static void _randomize(uint8_t *priv) {
	uint16_t c[MP_CRYPTO_MLKEM_N];
	unsigned int sbytes = MP_CRYPTO_MLKEM_K * MP_CRYPTO_MLKEM_POLY12;
	unsigned int z0 = sbytes + MP_CRYPTO_MLKEM_PUB + 32;
	unsigned int s1 = z0 + 32;
	unsigned int z1 = s1 + sbytes;
	unsigned int p, i;

	for(p = 0; p < MP_CRYPTO_MLKEM_K; p++) {
		for(i = 0; i < MP_CRYPTO_MLKEM_N; i++)
			c[i] = _coeff();
		_enc12(priv + p * MP_CRYPTO_MLKEM_POLY12, c);
		for(i = 0; i < MP_CRYPTO_MLKEM_N; i++)
			c[i] = _coeff();
		_enc12(priv + s1 + p * MP_CRYPTO_MLKEM_POLY12, c);
	}
	for(i = 0; i < 32; i++) {
		priv[z0 + i] = (uint8_t)rand();
		priv[z1 + i] = (uint8_t)rand();
	}
}

static void _op(int fixed, void *ctx) {
	uint8_t *fixed_key = ctx;
	uint8_t priv[MP_CRYPTO_MLKEM_PRIV];
	uint8_t ct[MP_CRYPTO_MLKEM_CT];
	uint8_t ss[32];
	unsigned int i;

	memcpy(priv, fixed_key, sizeof(priv));
	if(!fixed)
		_randomize(priv);
	for(i = 0; i < MP_CRYPTO_MLKEM_CT; i++)
		ct[i] = (uint8_t)rand();
	mp_crypto_mlkem_decaps(priv, sizeof(priv), ct, sizeof(ct), ss, sizeof(ss));
	memset(priv, 0, sizeof(priv));
	memset(ss, 0, sizeof(ss));
}

int main(void) {
	static uint8_t priv[MP_CRYPTO_MLKEM_PRIV];
	static uint8_t pub[MP_CRYPTO_MLKEM_PUB];
	uint8_t seed[64];
	unsigned int i;

	srand(0x4d4c4b31u);
	for(i = 0; i < 64; i++)
		seed[i] = (uint8_t)(i * 17u + 3u);
	if(mp_crypto_mlkem_keypair(seed, 64, priv, sizeof(priv), pub, sizeof(pub)) != TRUE) {
		fprintf(stderr, "tvla mlkem keypair failed\n");
		return(1);
	}
	/* Key generation is outside the traces. 100 runs stay well under a minute. */
	return(tvla_check("mlkem512", _op, priv, 1000));
}
