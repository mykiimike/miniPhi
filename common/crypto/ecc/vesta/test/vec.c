/* Host checks for the Vesta group. Not linked into the firmware.
 * Generator encoding matches CompElliptic / pasta_curves GroupEncoding.
 * 2*G, 3*G, 5*G and (n-1)*G were computed independently of this implementation.
 */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_ECC_VESTA
#include <mp.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include "../vesta.h"
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../bn/bn.c"
#undef _wide
#include "../vesta.c"

/* Zcash / pasta_curves generator G = (-1, 2). */
static const uint8_t g_x[32] = {
	0x00, 0x00, 0x00, 0x00, 0x21, 0xeb, 0x46, 0x8c, 0xdd, 0xa8, 0x94, 0x09, 0xfc, 0x98, 0x46, 0x22,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40,
};
static const uint8_t g_y[32] = {
	0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static const uint8_t g_enc[32] = {
	0x00, 0x00, 0x00, 0x00, 0x21, 0xeb, 0x46, 0x8c, 0xdd, 0xa8, 0x94, 0x09, 0xfc, 0x98, 0x46, 0x22,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40,
};
static const uint8_t g2_x[32] = {
	0x03, 0x00, 0x00, 0x70, 0xde, 0x06, 0x5f, 0xed, 0xe0, 0x09, 0x31, 0x44, 0xee, 0xe2, 0xfe, 0x0e,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1c,
};
static const uint8_t g2_y[32] = {
	0xfc, 0xff, 0xff, 0x2b, 0xfa, 0xa5, 0x3f, 0xda, 0x74, 0xe1, 0x6f, 0x56, 0xc9, 0x6e, 0x07, 0x17,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x2b,
};
static const uint8_t g2_enc[32] = {
	0x03, 0x00, 0x00, 0x70, 0xde, 0x06, 0x5f, 0xed, 0xe0, 0x09, 0x31, 0x44, 0xee, 0xe2, 0xfe, 0x0e,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1c,
};
static const uint8_t g3_x[32] = {
	0x5f, 0xce, 0x55, 0x6f, 0xeb, 0x6f, 0xee, 0x5a, 0x15, 0x56, 0x0d, 0xda, 0xba, 0xe1, 0x02, 0x24,
	0xb0, 0x26, 0xa5, 0xd0, 0x28, 0x1a, 0xf4, 0xc6, 0x13, 0x95, 0x5c, 0x39, 0xa8, 0x79, 0x78, 0x37,
};
static const uint8_t g3_y[32] = {
	0x86, 0x30, 0xe5, 0x4a, 0xfc, 0x83, 0xbd, 0xe7, 0x59, 0x2a, 0xbc, 0xce, 0x4a, 0xd9, 0x45, 0x7b,
	0x47, 0x62, 0x08, 0xf7, 0xbe, 0xae, 0x3b, 0x71, 0x16, 0x4d, 0x9a, 0x11, 0xf2, 0xad, 0x06, 0x20,
};
static const uint8_t g5_x[32] = {
	0x54, 0x80, 0xa3, 0x1d, 0xef, 0xb3, 0x0a, 0xd7, 0x5b, 0xa4, 0x23, 0xb1, 0x4d, 0xa3, 0x6a, 0xcb,
	0x46, 0xc1, 0xcf, 0xf7, 0x27, 0x57, 0x5a, 0x2a, 0x6b, 0x50, 0x90, 0x26, 0x2d, 0xa5, 0xe8, 0x23,
};
static const uint8_t g5_y[32] = {
	0xb4, 0x2d, 0x04, 0xe7, 0x42, 0x0d, 0x83, 0x05, 0x6b, 0x6a, 0x1f, 0xb8, 0xaa, 0xf6, 0x08, 0x91,
	0x53, 0x8b, 0x61, 0xb7, 0x6c, 0xc4, 0xc7, 0x47, 0xa0, 0x35, 0xac, 0xd3, 0xe0, 0x6a, 0x92, 0x13,
};
static const uint8_t ng_y[32] = {
	0xff, 0xff, 0xff, 0xff, 0x20, 0xeb, 0x46, 0x8c, 0xdd, 0xa8, 0x94, 0x09, 0xfc, 0x98, 0x46, 0x22,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40,
};
static const uint8_t ng_enc[32] = {
	0x00, 0x00, 0x00, 0x00, 0x21, 0xeb, 0x46, 0x8c, 0xdd, 0xa8, 0x94, 0x09, 0xfc, 0x98, 0x46, 0x22,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xc0,
};
static const uint8_t vesta_p[32] = {
	0x01, 0x00, 0x00, 0x00, 0x21, 0xeb, 0x46, 0x8c, 0xdd, 0xa8, 0x94, 0x09, 0xfc, 0x98, 0x46, 0x22,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40,
};
static const uint8_t vesta_n[32] = {
	0x01, 0x00, 0x00, 0x00, 0xed, 0x30, 0x2d, 0x99, 0x1b, 0xf9, 0x4c, 0x09, 0xfc, 0x98, 0x46, 0x22,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40,
};

static void put_small(uint8_t *out, unsigned int v) {
	memset(out, 0, 32);
	out[0] = (uint8_t)v;
}

static int same(const uint8_t *a, const uint8_t *b) {
	return(memcmp(a, b, 32) == 0);
}

int main(void) {
	uint8_t gx[32], gy[32], ox[32], oy[32], enc[32], dx[32], dy[32];
	uint8_t k[32], zx[32], zy[32], bad[32], nm1[32];
	unsigned int i;

	mp_crypto_vesta_base(gx, gy);
	if(!same(gx, g_x) || !same(gy, g_y))
		return(host_fail("G coords"));
	if(mp_crypto_vesta_on_curve(gx, gy) != YES)
		return(host_fail("G on curve"));
	if(mp_crypto_vesta_subgroup(gx, gy) != YES)
		return(host_fail("G subgroup"));
	if(mp_crypto_vesta_encode(enc, gx, gy) != YES || !same(enc, g_enc))
		return(host_fail("G encode"));
	if(mp_crypto_vesta_decode(dx, dy, g_enc) != YES || !same(dx, g_x) || !same(dy, g_y))
		return(host_fail("G decode"));

	put_small(k, 1);
	if(mp_crypto_vesta_base_mul(ox, oy, k) != YES || !same(ox, g_x) || !same(oy, g_y))
		return(host_fail("1G"));
	put_small(k, 2);
	if(mp_crypto_vesta_mul_public(ox, oy, k, gx, gy) != YES || !same(ox, g2_x) || !same(oy, g2_y))
		return(host_fail("2G public"));
	if(mp_crypto_vesta_mul(ox, oy, k, gx, gy) != YES || !same(ox, g2_x) || !same(oy, g2_y))
		return(host_fail("2G secret"));
	if(mp_crypto_vesta_encode(enc, g2_x, g2_y) != YES || !same(enc, g2_enc))
		return(host_fail("2G encode"));
	if(mp_crypto_vesta_decode(dx, dy, g2_enc) != YES || !same(dx, g2_x) || !same(dy, g2_y))
		return(host_fail("2G decode"));
	if(mp_crypto_vesta_add(ox, oy, gx, gy, gx, gy) != YES || !same(ox, g2_x) || !same(oy, g2_y))
		return(host_fail("G+G"));
	put_small(k, 3);
	if(mp_crypto_vesta_base_mul(ox, oy, k) != YES || !same(ox, g3_x) || !same(oy, g3_y))
		return(host_fail("3G"));
	if(mp_crypto_vesta_add(ox, oy, g2_x, g2_y, gx, gy) != YES || !same(ox, g3_x) || !same(oy, g3_y))
		return(host_fail("2G+G"));
	put_small(k, 5);
	if(mp_crypto_vesta_mul(ox, oy, k, gx, gy) != YES || !same(ox, g5_x) || !same(oy, g5_y))
		return(host_fail("5G"));

	memset(k, 0, 32);
	memset(ox, 0xa5, 32);
	memset(oy, 0xa5, 32);
	if(mp_crypto_vesta_base_mul(ox, oy, k) != YES)
		return(host_fail("0G"));
	for(i = 0; i < 32; i++)
		if(ox[i] || oy[i])
			return(host_fail("0G not identity"));
	memset(zx, 0, 32);
	memset(zy, 0, 32);
	if(mp_crypto_vesta_on_curve(zx, zy) != YES)
		return(host_fail("identity on curve"));
	if(mp_crypto_vesta_encode(enc, zx, zy) != YES)
		return(host_fail("identity encode"));
	for(i = 0; i < 32; i++)
		if(enc[i])
			return(host_fail("identity encoding"));
	if(mp_crypto_vesta_decode(dx, dy, enc) != YES || !same(dx, zx) || !same(dy, zy))
		return(host_fail("identity decode"));
	if(mp_crypto_vesta_add(ox, oy, gx, gy, zx, zy) != YES || !same(ox, gx) || !same(oy, gy))
		return(host_fail("G+O"));

	memcpy(nm1, vesta_n, 32);
	nm1[0] -= 1;
	if(mp_crypto_vesta_scalar_ok(nm1) != YES)
		return(host_fail("n-1"));
	if(mp_crypto_vesta_base_mul(ox, oy, nm1) != YES || !same(ox, g_x) || !same(oy, ng_y))
		return(host_fail("(n-1)G"));
	if(mp_crypto_vesta_encode(enc, ox, oy) != YES || !same(enc, ng_enc))
		return(host_fail("-G encode"));
	if(mp_crypto_vesta_decode(dx, dy, ng_enc) != YES || !same(dx, g_x) || !same(dy, ng_y))
		return(host_fail("-G decode"));
	if(mp_crypto_vesta_add(ox, oy, gx, gy, g_x, ng_y) != YES)
		return(host_fail("G-G"));
	for(i = 0; i < 32; i++)
		if(ox[i] || oy[i])
			return(host_fail("G-G not identity"));

	if(mp_crypto_vesta_scalar_ok(vesta_n) != NO)
		return(host_fail("k = n"));
	memset(ox, 0xa5, 32);
	memset(oy, 0xa5, 32);
	if(mp_crypto_vesta_mul_public(ox, oy, vesta_n, gx, gy) != NO)
		return(host_fail("nG accepted"));
	if(ox[0] != 0xa5 || oy[0] != 0xa5)
		return(host_fail("nG wrote"));

	if(mp_crypto_vesta_on_curve(vesta_p, g_y) != NO)
		return(host_fail("x = p"));
	if(mp_crypto_vesta_on_curve(g_x, vesta_p) != NO)
		return(host_fail("y = p"));
	put_small(bad, 1);
	if(mp_crypto_vesta_on_curve(bad, bad) != NO)
		return(host_fail("off curve"));
	memcpy(enc, g_enc, 32);
	enc[31] |= 0x80;
	if(mp_crypto_vesta_decode(dx, dy, enc) != YES || !same(dx, g_x) || !same(dy, ng_y))
		return(host_fail("G sign flip"));
	memcpy(enc, vesta_p, 32);
	if(mp_crypto_vesta_decode(dx, dy, enc) != NO)
		return(host_fail("decode x = p"));
	memset(enc, 0, 32);
	enc[31] = 0x80;
	if(mp_crypto_vesta_decode(dx, dy, enc) != NO)
		return(host_fail("identity with sign"));
	/* x = 1: 1 + 5 = 6. If 6 is not a square the decode must fail; if it is,
	 * the recovered point must lie on the curve. Either way a non-square x
	 * is found by walking small x until decode rejects. */
	{
		int rejected = 0;

		for(i = 1; i < 32; i++) {
			memset(enc, 0, 32);
			enc[0] = (uint8_t)i;
			if(mp_crypto_vesta_decode(dx, dy, enc) != YES)
				rejected = 1;
			else if(mp_crypto_vesta_on_curve(dx, dy) != YES)
				return(host_fail("decode off curve"));
		}
		if(!rejected)
			return(host_fail("no non-residue"));
	}

#ifdef MP_CRYPTO_SCA
	put_small(k, 2);
	memset(ox, 0xa5, 32);
	memset(oy, 0xa5, 32);
	test_mask_entropy_fail = 1;
	if(mp_crypto_vesta_mul(ox, oy, k, gx, gy) != NO)
		return(host_fail("entropy"));
	if(ox[0] != 0xa5 || oy[0] != 0xa5)
		return(host_fail("entropy wrote"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_vesta_mul(ox, oy, k, gx, gy) != YES || !same(ox, g2_x) || !same(oy, g2_y))
		return(host_fail("sca 2G"));
#endif
	host_report("vesta");
	return(0);
}
