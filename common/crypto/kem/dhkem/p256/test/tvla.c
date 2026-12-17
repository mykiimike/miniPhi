/* Leakage test. Not linked into the firmware.
 * Secret: the scalar, fixed or a fresh valid one. Public: a fresh point
 * from a public scalar times G.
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
#define SUPPORT_COMMON_CRYPTO_KEM_P256
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <tvla.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/hkdf.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/weierstrass.h>
#include <crypto/p256.h>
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
#include "../../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../../bn/bn.c"
#undef _wide
#include "../../../../ecc/weierstrass/weierstrass.c"
#include "../../../dhkem.c"
#include "../p256.c"

static const uint8_t n_be[32] = {
	0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xbc, 0xe6, 0xfa, 0xad, 0xa7, 0x17, 0x9e, 0x84, 0xf3, 0xb9, 0xca, 0xc2, 0xfc, 0x63, 0x25, 0x51,
};

static void fill(void *out, unsigned int n) {
	uint8_t *p = out;
	unsigned int i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)rand();
}

static int scalar_ok(const uint8_t p[32]) {
	int i, nz = 0, less = 0, more = 0;

	for(i = 0; i < 32; i++) {
		nz |= p[i];
		if(!less && !more) {
			if(p[i] < n_be[i])
				less = 1;
			else if(p[i] > n_be[i])
				more = 1;
		}
	}
	return(nz && less);
}

static void op(int fixed, void *ctx) {
	static const uint8_t secret[32] = {
		0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88,
		0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff, 0x01,
		0x10, 0x32, 0x54, 0x76, 0x98, 0xba, 0xdc, 0xfe,
		0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef
	};
	const mp_crypto_weierstrass_curve_t *curve = mp_crypto_weierstrass_p256();
	uint8_t scalar[32], pubk[32], gx[32], gy[32], px[32], py[32], ox[32], oy[32];

	(void)ctx;
	if(fixed)
		memcpy(scalar, secret, 32);
	else {
		do
			fill(scalar, 32);
		while(!scalar_ok(scalar));
	}
	do
		fill(pubk, 32);
	while(!scalar_ok(pubk));
	mp_crypto_weierstrass_base(curve, gx, gy);
	if(mp_crypto_weierstrass_mul_public(curve, pubk, 32, gx, gy, px, py) != YES)
		return;
	(void)mp_crypto_weierstrass_mul_secret(curve, scalar, 32, px, py, ox, oy);
	mp_crypto_wipe(scalar, sizeof(scalar));
	mp_crypto_wipe(ox, sizeof(ox));
	mp_crypto_wipe(oy, sizeof(oy));
}

int main(void) {
	srand(0x256);
	return(tvla_check("p256", op, NULL, 80));
}
