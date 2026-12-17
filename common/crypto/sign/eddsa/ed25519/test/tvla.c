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

#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_ED25519
#define SUPPORT_COMMON_CRYPTO_ECC_EDWARDS_ED25519
#include <mp.h>
#include <tvla.h>
#include <crypto/sha512.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/ed25519.h>

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include "../../../../ct/ct.c"
#define _sha512_k _phi_sha512_k
#define _sha512_iv _phi_sha512_iv
#include "../../../../hash/sha512/sha512.c"
#undef _sha512_k
#undef _sha512_iv
#include "../../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../../bn/bn.c"
#undef _wide
#include "../../../../ecc/edwards/ed25519/ed25519.c"
#include "../ed25519.c"

static void fill(void *out, unsigned int n) {
	uint8_t *p = out;
	unsigned int i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)rand();
}

static void op(int fixed, void *ctx) {
	static const uint8_t secret[MP_CRYPTO_ED25519_SEED] = {
		0x9d, 0x61, 0xb1, 0x9d, 0xef, 0xfd, 0x5a, 0x60, 0xba, 0x84, 0x4a, 0xf4, 0x92, 0xec, 0x2c, 0xc4,
		0x44, 0x49, 0xc5, 0x69, 0x7b, 0x32, 0x69, 0x19, 0x70, 0x3b, 0xac, 0x03, 0x1c, 0xae, 0x7f, 0x60,
	};
	uint8_t seed[MP_CRYPTO_ED25519_SEED], priv[MP_CRYPTO_ED25519_PRIV], out[MP_CRYPTO_ED25519_PRIV];
	uint8_t msg[16], sig[MP_CRYPTO_ED25519_SIG];

	(void)ctx;
	if(fixed)
		memcpy(seed, secret, sizeof(seed));
	else
		fill(seed, sizeof(seed));
	if(mp_crypto_ed25519_priv_import(seed, priv) != TRUE)
		return;
	fill(msg, 16);
	mp_crypto_ed25519_sign_to(priv, out, msg, 16, sig);
}

int main(void) {
	srand(0xed25519);
	return(tvla_check("ed25519", op, NULL, 200));
}
