/* Leakage test. Not linked into the firmware.
 * Secret: the seed, fixed or fresh. Public: the message, fresh and the same length either way.
 * import builds A from unrecombined shares. sign_to converts the nonce the same way
 * and writes the refreshed key to a second buffer.
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#ifndef MP_CRYPTO_SCA
#define MP_CRYPTO_SCA 1
#endif
#ifndef MP_CRYPTO_MASK_TVLA
#define MP_CRYPTO_MASK_TVLA 1
#endif

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_EDDSA_ED448
#define SUPPORT_COMMON_CRYPTO_ECC_EDWARDS_ED448
#include <mp.h>
#include <tvla.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/ed448.h>

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include "../../../../ct/ct.c"
#include "../../../../hash/shake/shake.c"
#include "../../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../../bn/bn.c"
#undef _wide
#include "../../../../ecc/edwards/ed448/ed448.c"
#include "../ed448.c"

static void fill(void *out, unsigned int n) {
	uint8_t *p = out;
	unsigned int i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)rand();
}

static void op(int fixed, void *ctx) {
	static const uint8_t secret[MP_CRYPTO_ED448_SEED] = {
		0x6c, 0x82, 0xa5, 0x62, 0xcb, 0x80, 0x8d, 0x10, 0xd6, 0x32, 0xbe, 0x89, 0xc8, 0x51, 0x3e, 0xbf,
		0x6c, 0x92, 0x9f, 0x34, 0xdd, 0xfa, 0x8c, 0x9f, 0x63, 0xc9, 0x96, 0x0e, 0xf6, 0xe3, 0x48, 0xa3,
		0x52, 0x8c, 0x8a, 0x3f, 0xcc, 0x2f, 0x04, 0x4e, 0x39, 0xa3, 0xfc, 0x5b, 0x94, 0x49, 0x2f, 0x8f,
		0x03, 0x2e, 0x75, 0x49, 0xa2, 0x00, 0x98, 0xf9, 0x5b,
	};
	uint8_t seed[MP_CRYPTO_ED448_SEED], priv[MP_CRYPTO_ED448_PRIV], out[MP_CRYPTO_ED448_PRIV];
	uint8_t msg[16], sig[MP_CRYPTO_ED448_SIG];

	(void)ctx;
	if(fixed)
		memcpy(seed, secret, sizeof(seed));
	else
		fill(seed, sizeof(seed));
	if(mp_crypto_ed448_priv_import(seed, priv) != TRUE)
		return;
	fill(msg, 16);
	mp_crypto_ed448_sign_to(priv, out, msg, 16, sig);
}

int main(void) {
	srand(0xed448);
	return(tvla_check("ed448", op, NULL, 200));
}
