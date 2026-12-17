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
#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_KDF_HKDF
#define SUPPORT_COMMON_CRYPTO_KEM
#define SUPPORT_COMMON_CRYPTO_KEM_X448
#define SUPPORT_COMMON_CRYPTO_ECC_MONTGOMERY_CURVE448
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <tvla.h>
#include <crypto/sha512.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/hkdf.h>
#include <crypto/x448.h>
#include <crypto/kem.h>

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include "../../../../ct/ct.c"
#define _sha512_k _phi_sha512_k
#define _sha512_iv _phi_sha512_iv
#include "../../../../hash/sha512/sha512.c"
#undef _sha512_k
#undef _sha512_iv
#include "../../../../hash/index.c"
#include "../../../../mac/hmac/hmac.c"
#include "../../../../kdf/hkdf/hkdf.c"
#include "../../../dhkem.c"
#include "../../../../ecc/montgomery/curve448/curve448.c"
#include "../x448.c"

static void fill(void *out, unsigned int n) {
	uint8_t *p = out;
	unsigned int i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)rand();
}

static void op(int fixed, void *ctx) {
	static const uint8_t secret[56] = {
		0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88,
		0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff, 0x01,
		0x10, 0x32, 0x54, 0x76, 0x98, 0xba, 0xdc, 0xfe,
		0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef,
		0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10,
		0x0f, 0x1e, 0x2d, 0x3c, 0x4b, 0x5a, 0x69, 0x78,
		0x87, 0x96, 0xa5, 0xb4, 0xc3, 0xd2, 0xe1, 0xf0
	};
	uint8_t scalar[56], point[56], out[56];

	(void)ctx;
	if(fixed)
		memcpy(scalar, secret, 56);
	else
		fill(scalar, 56);
	fill(point, 56);
	mp_crypto_x448(out, scalar, point);
}

int main(void) {
	srand(0x448);
	return(tvla_check("x448", op, NULL, 400));
}
