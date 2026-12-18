/* cttaint-sca */
/* Ristretto255 scalar multiply. The scalar is secret. The point encoding is
 * public. The product stays secret. Decode, encode, add and the one-way map
 * run on public encodings. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_ECC_RISTRETTO255
#define SUPPORT_COMMON_CRYPTO_ECC_EDWARDS_ED25519
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ristretto255.h>
#include "harness.h"

#include "../../crypto/lock/lock.c"
#define _wide _bn_wide
#include "../../crypto/bn/bn.c"
#undef _wide
#include "../../crypto/ecc/edwards/ed25519/ed25519.c"
#include "../../crypto/ecc/ristretto255/ristretto255.c"

static const uint8_t gen[32] = {
	0xe2, 0xf2, 0xae, 0x0a, 0x6a, 0xbc, 0x4e, 0x71, 0xa8, 0x84, 0xa9, 0x61, 0xc5, 0x00, 0x51, 0x5f,
	0x58, 0xe3, 0x0b, 0x6a, 0xa5, 0x82, 0xdd, 0x8d, 0xb6, 0xa6, 0x59, 0x45, 0xe0, 0x8d, 0x2d, 0x76,
};

int main(void) {
	mp_crypto_ristretto255_t p, r;
	uint8_t scalar[32], out[32], point[32];

	ct_set(scalar, sizeof(scalar), 0x42);
	memcpy(point, gen, 32);
	ct_public(point, sizeof(point));
	if(mp_crypto_ristretto255_decode(&p, point) != TRUE) {
		fprintf(stderr, "ristretto255 decode failed\n");
		return(2);
	}
	ct_poison(scalar, sizeof(scalar));
	if(mp_crypto_ristretto255_scalarmult(&r, scalar, &p) != TRUE) {
		fprintf(stderr, "ristretto255 scalarmult failed\n");
		return(2);
	}
	ct_use(&r, sizeof(r));
	mp_crypto_ristretto255_encode(out, &r);
	ct_use(out, sizeof(out));
	if(mp_crypto_ristretto255_scalarmult_base(&r, scalar) != TRUE) {
		fprintf(stderr, "ristretto255 base mul failed\n");
		return(2);
	}
	ct_use(&r, sizeof(r));
	return(0);
}
