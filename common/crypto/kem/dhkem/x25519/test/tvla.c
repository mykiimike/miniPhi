/* Leakage test. Not linked into the firmware.
 * Secret: the scalar, fixed or fresh. Public: the u-coordinate, fresh either way.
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

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_KDF_HKDF
#define SUPPORT_COMMON_CRYPTO_KEM
#define SUPPORT_COMMON_CRYPTO_KEM_X25519
#define SUPPORT_COMMON_CRYPTO_ECC_MONTGOMERY_CURVE25519
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <tvla.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/hkdf.h>
#include <crypto/x25519.h>
#include <crypto/kem.h>

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include "../../../../ct/ct.c"
#define _sha256_k _phi_sha256_k
#define _sha256_iv _phi_sha256_iv
#define _sha256_block _phi_sha256_block
#include "../../../../hash/sha256/sha256.c"
#undef _sha256_k
#undef _sha256_iv
#undef _sha256_block
#include "../../../../hash/index.c"
#include "../../../../mac/hmac/hmac.c"
#include "../../../../kdf/hkdf/hkdf.c"
#include "../../../dhkem.c"
#include "../../../../ecc/montgomery/curve25519/curve25519.c"
#include "../x25519.c"

static void fill(void *out, unsigned int n) {
	uint8_t *p = out;
	unsigned int i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)rand();
}

static void op(int fixed, void *ctx) {
	static const uint8_t secret[32] = {
		0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88,
		0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff, 0x01,
		0x10, 0x32, 0x54, 0x76, 0x98, 0xba, 0xdc, 0xfe,
		0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef
	};
	uint8_t scalar[32], point[32], out[32];

	(void)ctx;
	if(fixed)
		memcpy(scalar, secret, 32);
	else
		fill(scalar, 32);
	fill(point, 32);
	mp_crypto_x25519(out, scalar, point);
}

int main(void) {
	srand(0x25519);
	return(tvla_check("x25519", op, NULL, 120));
}
