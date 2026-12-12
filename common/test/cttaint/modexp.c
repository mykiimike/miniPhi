/* RSA private operation: mp_crypto_bn_modexp. The exponent is secret.
 * Base and odd modulus are public. Eight words (256 bits) take the same
 * left-to-right loop as a wider RSA exponent. The power stays secret. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_BN
#include <mp.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include "harness.h"

#include "../../crypto/lock/lock.c"
#define _wide _bn_wide
#include "../../crypto/bn/bn.c"
#undef _wide

int main(void) {
	uint32_t base[8], exp[8], mod[8], out[8];
	unsigned int i;

	for(i = 0; i < 8; i++) {
		base[i] = 0x11111111u * (i + 1u);
		exp[i] = 0xA5A5A5A5u ^ (0x01010101u * i);
		mod[i] = 0xFFFFFFFFu;
	}
	mod[0] = 0xFFFFFFFBu;
	ct_public(base, sizeof(base));
	ct_public(mod, sizeof(mod));
	ct_public(out, sizeof(out));
	ct_poison(exp, sizeof(exp));
	ct_sink_byte = (uint8_t)mp_crypto_bn_modexp(out, base, exp, 8, mod, 8);
	ct_use(out, sizeof(out));
	return(0);
}
