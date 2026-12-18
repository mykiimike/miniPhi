/* Leakage of masked scrypt. salsa measures Salsa20/8 alone. full runs
 * N=2 r=1 p=1, so ROMix, the oblivious V scan and both PBKDF2 calls
 * are included. N=16 fills the TVLA point cap with mask_and probes
 * from the oblivious scan. The secret is the password, fixed or
 * random. Salt is public and redrawn. The opened-word control must
 * be detected. One share must not. */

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
#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_KDF_PBKDF2
#define SUPPORT_COMMON_CRYPTO_KDF_SCRYPT
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <tvla.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/pbkdf2.h>
#include <crypto/scrypt.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include <crypto/ct.h>
#include "../../../ct/ct.c"
#include "../../../hash/sha256/sha256.c"
#include "../../../hash/index.c"
#include "../../../mac/hmac/hmac.c"
#include "../../pbkdf2/pbkdf2.c"
#include "../scrypt.c"

static void salsa(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	uint8_t in0[64], in1[64], out0[64], out1[64], secret[64];
	unsigned int i;

	(void)ctx;
	if(fixed)
		memset(secret, 0x00, sizeof(secret));
	else {
		for(i = 0; i < sizeof(secret); i++)
			secret[i] = (uint8_t)rand();
	}
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	for(i = 0; i < sizeof(secret); i++) {
		in1[i] = (uint8_t)mp_crypto_mask_word(&rng);
		in0[i] = (uint8_t)(secret[i] ^ in1[i]);
	}
	_salsa20_8_m(&rng, in0, in1, out0, out1);
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(secret, sizeof(secret));
	mp_crypto_wipe(in0, sizeof(in0));
	mp_crypto_wipe(in1, sizeof(in1));
	mp_crypto_wipe(out0, sizeof(out0));
	mp_crypto_wipe(out1, sizeof(out1));
}

static void full(int fixed, void *ctx) {
	uint8_t password[16], salt[8], out[32], *ws;
	size_t bytes, align;
	unsigned int i;

	(void)ctx;
	if(fixed)
		memset(password, 0x3c, sizeof(password));
	else {
		for(i = 0; i < sizeof(password); i++)
			password[i] = (uint8_t)rand();
	}
	for(i = 0; i < sizeof(salt); i++)
		salt[i] = (uint8_t)rand();
	if(mp_crypto_scrypt_workspace(2, 1, 1, &bytes, &align) != TRUE)
		return;
	ws = malloc(bytes);
	if(!ws)
		return;
	mp_crypto_scrypt(password, sizeof(password), salt, sizeof(salt), 2, 1, 1, ws, bytes, out, sizeof(out));
	free(ws);
	mp_crypto_wipe(password, sizeof(password));
	mp_crypto_wipe(out, sizeof(out));
}

static void leak(int fixed, void *ctx) {
	uint8_t secret[4];
	unsigned int i;
	uint32_t w;

	(void)ctx;
	if(fixed)
		memset(secret, 0x00, sizeof(secret));
	else {
		for(i = 0; i < sizeof(secret); i++)
			secret[i] = (uint8_t)rand();
	}
	w = (uint32_t)secret[0] | ((uint32_t)secret[1] << 8) | ((uint32_t)secret[2] << 16) | ((uint32_t)secret[3] << 24);
	mp_crypto_mask_tvla_probe(w);
}

static void one(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	uint8_t secret[4];
	unsigned int i;
	uint32_t s[2], w;

	(void)ctx;
	if(fixed)
		memset(secret, 0x00, sizeof(secret));
	else {
		for(i = 0; i < sizeof(secret); i++)
			secret[i] = (uint8_t)rand();
	}
	w = (uint32_t)secret[0] | ((uint32_t)secret[1] << 8) | ((uint32_t)secret[2] << 16) | ((uint32_t)secret[3] << 24);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	s[1] = mp_crypto_mask_word(&rng);
	s[0] = w ^ s[1];
	mp_crypto_mask_tvla_probe(s[0]);
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(s, sizeof(s));
}

int main(void) {
	if(tvla_check("scrypt-salsa20-8", salsa, NULL, 80) != 0)
		return(1);
	if(tvla_check("scrypt-full", full, NULL, 80) != 0)
		return(1);
	if(tvla_check("scrypt-open", leak, NULL, 40) != 1)
		return(1);
	if(tvla_check("scrypt-share", one, NULL, 40) != 0)
		return(1);
	return(0);
}
