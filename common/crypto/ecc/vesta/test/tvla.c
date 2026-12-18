/* Leakage test. Not linked into the firmware.
 * Secret: the scalar, fixed or a fresh canonical one.
 * Public: a fresh point k*G. The run is the secret scalar multiplication.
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

#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_ECC_VESTA
#include <mp.h>
#include <tvla.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include "../vesta.h"

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include "../../../ct/ct.c"
#include "../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../bn/bn.c"
#undef _wide
#include "../vesta.c"

static const uint8_t vesta_n[32] = {
	0x01, 0x00, 0x00, 0x00, 0xed, 0x30, 0x2d, 0x99, 0x1b, 0xf9, 0x4c, 0x09, 0xfc, 0x98, 0x46, 0x22,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40,
};

static void fill(void *out, unsigned int n) {
	uint8_t *p = out;
	unsigned int i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)rand();
}

/* 1 when 0 < k < n. Little-endian compare, test randomness only. */
static int scalar_ok(const uint8_t k[32]) {
	int i, nz = 0, less = 0, more = 0;

	for(i = 31; i >= 0; i--) {
		nz |= k[i];
		if(!less && !more) {
			if(k[i] < vesta_n[i])
				less = 1;
			else if(k[i] > vesta_n[i])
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
		0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0x0e
	};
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
	mp_crypto_vesta_base(gx, gy);
	if(mp_crypto_vesta_mul_public(px, py, pubk, gx, gy) != YES)
		return;
	(void)mp_crypto_vesta_mul(ox, oy, scalar, px, py);
	mp_crypto_wipe(scalar, sizeof(scalar));
	mp_crypto_wipe(ox, sizeof(ox));
	mp_crypto_wipe(oy, sizeof(oy));
}

int main(void) {
	srand(0x7e57a);
	return(tvla_check("vesta", op, NULL, 40));
}
