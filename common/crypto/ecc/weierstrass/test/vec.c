/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * miniPhi - RTOS                                                          *
 * Copyright (C) 2026  Michael VERGOZ                                      *
 *                                                                         *
 * This program is free software; you can redistribute it and/or modify    *
 * it under the terms of the GNU General Public License as published by    *
 * the Free Software Foundation; either version 3 of the License, or       *
 * (at your option) any later version.                                     *
 *                                                                         *
 * This program is distributed in the hope that it will be useful,         *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of          *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the           *
 * GNU General Public License for more details.                            *
 *                                                                         *
 * You should have received a copy of the GNU General Public License       *
 * along with this program; if not, write to the Free Software Foundation, *
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301  USA       *
 *                                                                         *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* Host checks for the shared Weierstrass slice. Not linked into the firmware. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP256R1
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP384R1
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP512R1
#include <mp.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include "../weierstrass.h"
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
#include "../weierstrass.c"

/* 2*G, independent of this implementation. */
static const uint8_t p256_2x[32] = {
	0x7c, 0xf2, 0x7b, 0x18, 0x8d, 0x03, 0x4f, 0x7e, 0x8a, 0x52, 0x38, 0x03, 0x04, 0xb5, 0x1a, 0xc3,
	0xc0, 0x89, 0x69, 0xe2, 0x77, 0xf2, 0x1b, 0x35, 0xa6, 0x0b, 0x48, 0xfc, 0x47, 0x66, 0x99, 0x78,
};
static const uint8_t p256_2y[32] = {
	0x07, 0x77, 0x55, 0x10, 0xdb, 0x8e, 0xd0, 0x40, 0x29, 0x3d, 0x9a, 0xc6, 0x9f, 0x74, 0x30, 0xdb,
	0xba, 0x7d, 0xad, 0xe6, 0x3c, 0xe9, 0x82, 0x29, 0x9e, 0x04, 0xb7, 0x9d, 0x22, 0x78, 0x73, 0xd1,
};
static const uint8_t p384_2x[48] = {
	0x08, 0xd9, 0x99, 0x05, 0x7b, 0xa3, 0xd2, 0xd9, 0x69, 0x26, 0x00, 0x45, 0xc5, 0x5b, 0x97, 0xf0,
	0x89, 0x02, 0x59, 0x59, 0xa6, 0xf4, 0x34, 0xd6, 0x51, 0xd2, 0x07, 0xd1, 0x9f, 0xb9, 0x6e, 0x9e,
	0x4f, 0xe0, 0xe8, 0x6e, 0xbe, 0x0e, 0x64, 0xf8, 0x5b, 0x96, 0xa9, 0xc7, 0x52, 0x95, 0xdf, 0x61,
};
static const uint8_t secp256k1_2x[32] = {
	0xc6, 0x04, 0x7f, 0x94, 0x41, 0xed, 0x7d, 0x6d, 0x30, 0x45, 0x40, 0x6e, 0x95, 0xc0, 0x7c, 0xd8,
	0x5c, 0x77, 0x8e, 0x4b, 0x8c, 0xef, 0x3c, 0xa7, 0xab, 0xac, 0x09, 0xb9, 0x5c, 0x70, 0x9e, 0xe5,
};
static const uint8_t secp256k1_2y[32] = {
	0x1a, 0xe1, 0x68, 0xfe, 0xa6, 0x3d, 0xc3, 0x39, 0xa3, 0xc5, 0x84, 0x19, 0x46, 0x6c, 0xea, 0xee,
	0xf7, 0xf6, 0x32, 0x65, 0x32, 0x66, 0xd0, 0xe1, 0x23, 0x64, 0x31, 0xa9, 0x50, 0xcf, 0xe5, 0x2a,
};
static const uint8_t p384_2y[48] = {
	0x8e, 0x80, 0xf1, 0xfa, 0x5b, 0x1b, 0x3c, 0xed, 0xb7, 0xbf, 0xe8, 0xdf, 0xfd, 0x6d, 0xba, 0x74,
	0xb2, 0x75, 0xd8, 0x75, 0xbc, 0x6c, 0xc4, 0x3e, 0x90, 0x4e, 0x50, 0x5f, 0x25, 0x6a, 0xb4, 0x25,
	0x5f, 0xfd, 0x43, 0xe9, 0x4d, 0x39, 0xe2, 0x2d, 0x61, 0x50, 0x1e, 0x70, 0x0a, 0x94, 0x0e, 0x80,
};

/* RFC 5639 brainpoolP256r1 2*G, independent of this implementation. */
static const uint8_t bp256_2x[32] = {
	0x74, 0x3c, 0xf1, 0xb8, 0xb5, 0xcd, 0x4f, 0x2e, 0xb5, 0x5f, 0x8a, 0xa3, 0x69, 0x59, 0x3a, 0xc4,
	0x36, 0xef, 0x04, 0x41, 0x66, 0x69, 0x9e, 0x37, 0xd5, 0x1a, 0x14, 0xc2, 0xce, 0x13, 0xea, 0x0e,
};
static const uint8_t bp256_2y[32] = {
	0x36, 0xed, 0x16, 0x33, 0x37, 0xde, 0xba, 0x9c, 0x94, 0x6f, 0xe0, 0xbb, 0x77, 0x65, 0x29, 0xda,
	0x38, 0xdf, 0x05, 0x9f, 0x69, 0x24, 0x94, 0x06, 0x89, 0x2a, 0xda, 0x09, 0x7e, 0xeb, 0x7c, 0xd4,
};
static const uint8_t bp384_2x[48] = {
	0x22, 0x82, 0xbc, 0x38, 0x2a, 0x2f, 0x4d, 0xfc, 0xb9, 0x5c, 0x34, 0x95, 0xd7, 0xb4, 0xfd, 0x59,
	0x0a, 0xd5, 0x20, 0xb3, 0xeb, 0x6b, 0xe4, 0xd6, 0xec, 0x2f, 0x80, 0xc4, 0xe0, 0xf7, 0x0d, 0xf8,
	0x7c, 0x4b, 0xa7, 0x4a, 0x09, 0xb5, 0x53, 0xeb, 0xb4, 0x27, 0xb5, 0x8d, 0xf9, 0xd5, 0x9f, 0xca,
};
static const uint8_t bp384_2y[48] = {
	0x0e, 0xdd, 0xa8, 0x37, 0x73, 0xac, 0x68, 0x73, 0x57, 0x68, 0xd1, 0x4a, 0x24, 0xf3, 0x7a, 0x57,
	0xce, 0x9b, 0xed, 0xbc, 0x17, 0x09, 0x21, 0xce, 0x4d, 0x89, 0xdd, 0x05, 0x17, 0x28, 0xfc, 0x3e,
	0xb4, 0xb4, 0xea, 0x69, 0xab, 0x64, 0xfc, 0x28, 0x8f, 0x1b, 0x29, 0x50, 0x2b, 0x6e, 0x1d, 0x30,
};
static const uint8_t bp512_2x[64] = {
	0x9f, 0x49, 0x45, 0xf6, 0x80, 0xed, 0xf9, 0x80, 0x0a, 0x63, 0x28, 0x57, 0x58, 0xf3, 0x99, 0xb3,
	0xd1, 0x8d, 0x81, 0x41, 0xb8, 0xa1, 0x80, 0x64, 0xa3, 0x0d, 0x30, 0x35, 0xf4, 0xcb, 0x65, 0x81,
	0x95, 0x78, 0x77, 0xf3, 0xa8, 0xf0, 0xf7, 0x25, 0x97, 0x11, 0x6e, 0x70, 0x29, 0x15, 0xa4, 0xf4,
	0xf6, 0x98, 0xf4, 0x04, 0x08, 0x9a, 0x4c, 0xc5, 0x08, 0x04, 0x47, 0xde, 0xf0, 0x2f, 0x48, 0x50,
};
static const uint8_t bp512_2y[64] = {
	0x6d, 0x6b, 0x4b, 0x18, 0x8b, 0x69, 0x9c, 0x56, 0x49, 0x82, 0x6b, 0x71, 0x62, 0x92, 0xf2, 0x9d,
	0x14, 0x9c, 0xe1, 0x23, 0x8d, 0x3f, 0x1e, 0x0f, 0x5a, 0x2c, 0x36, 0x6b, 0x03, 0xe5, 0xd1, 0xb2,
	0xfd, 0xf9, 0x9b, 0xb1, 0x70, 0x9c, 0x70, 0x0f, 0xa5, 0xc3, 0xb6, 0x02, 0xb0, 0x96, 0x0c, 0xbf,
	0x63, 0xa4, 0x2e, 0x41, 0x81, 0xfd, 0x92, 0x9c, 0xe2, 0x69, 0xad, 0x21, 0xbe, 0x59, 0x2e, 0x71,
};

static void put_small(uint8_t *out, unsigned int n, unsigned int v) {
	memset(out, 0, n);
	out[n - 1] = (uint8_t)v;
}

static int expect_mul(const mp_crypto_weierstrass_curve_t *c, unsigned int k, const uint8_t *x, const uint8_t *y, int secret) {
	uint8_t sc[64], ox[64], oy[64], gx[64], gy[64];
	mp_bool_t ok;

	put_small(sc, (unsigned int)c->bytes, k);
	memset(ox, 0xa5, sizeof(ox));
	memset(oy, 0xa5, sizeof(oy));
	mp_crypto_weierstrass_base(c, gx, gy);
	if(secret)
		ok = mp_crypto_weierstrass_mul_secret(c, sc, (unsigned int)c->bytes, gx, gy, ox, oy);
	else
		ok = mp_crypto_weierstrass_mul_public(c, sc, (unsigned int)c->bytes, gx, gy, ox, oy);
	if(ok != YES || memcmp(ox, x, (size_t)c->bytes) != 0 || memcmp(oy, y, (size_t)c->bytes) != 0)
		return(0);
	return(1);
}

static int point_checks(const mp_crypto_weierstrass_curve_t *c) {
	uint8_t gx[64], gy[64], sec1[1 + 128], bad[64], one[64], order[64];
	uint32_t nm1[MP_CRYPTO_WEIERSTRASS_LIMBS];
	unsigned int n = (unsigned int)c->bytes;
	unsigned int i;

	mp_crypto_weierstrass_base(c, gx, gy);
	if(mp_crypto_weierstrass_affine_ok(c, gx, gy) != YES)
		return(host_fail("G"));
	put_small(one, n, 1);
	if(mp_crypto_weierstrass_affine_ok(c, one, one) != NO)
		return(host_fail("off curve"));
	{
		mp_crypto_lock_t bn = mp_crypto_bn_enter();

		mp_crypto_bn_to_be(bad, n, c->p, c->words);
		mp_crypto_bn_leave(bn);
	}
	if(mp_crypto_weierstrass_affine_ok(c, bad, one) != NO)
		return(host_fail("x = p"));
	sec1[0] = 0x00;
	if(mp_crypto_weierstrass_sec1_ok(c, sec1, 1, MP_CRYPTO_WEIERSTRASS_PUB, NULL, NULL) != NO)
		return(host_fail("infinity"));
	sec1[0] = 0x04;
	memcpy(sec1 + 1, gx, n);
	memcpy(sec1 + 1 + n, gy, n);
	memset(bad, 0xa5, sizeof(bad));
	memset(one, 0xa5, sizeof(one));
	if(mp_crypto_weierstrass_sec1_ok(c, sec1, 1 + n + n, MP_CRYPTO_WEIERSTRASS_PUB, bad, one) != YES)
		return(host_fail("sec1 G"));
	if(memcmp(bad, gx, n) != 0 || memcmp(one, gy, n) != 0)
		return(host_fail("sec1 coords"));
	sec1[0] = 0x02;
	if(mp_crypto_weierstrass_sec1_ok(c, sec1, 1 + n + n, MP_CRYPTO_WEIERSTRASS_PUB, NULL, NULL) != NO)
		return(host_fail("compressed"));
	sec1[0] = 0x06;
	if(mp_crypto_weierstrass_sec1_ok(c, sec1, 1 + n + n, MP_CRYPTO_WEIERSTRASS_PUB, NULL, NULL) != NO)
		return(host_fail("hybrid"));
	if(mp_crypto_weierstrass_sec1_ok(c, sec1, n, MP_CRYPTO_WEIERSTRASS_PUB, NULL, NULL) != NO)
		return(host_fail("short"));
	if(mp_crypto_weierstrass_sec1_ok(c, sec1, 2 + n + n, 0, NULL, NULL) != NO)
		return(host_fail("flags"));
	sec1[0] = 0x04;
	{
		mp_crypto_lock_t bn = mp_crypto_bn_enter();

		mp_crypto_bn_to_be(sec1 + 1, n, c->p, c->words);
		mp_crypto_bn_leave(bn);
	}
	if(mp_crypto_weierstrass_sec1_ok(c, sec1, 1 + n + n, MP_CRYPTO_WEIERSTRASS_PUB, NULL, NULL) != NO)
		return(host_fail("sec1 x = p"));
	put_small(one, n, 1);
	if(mp_crypto_weierstrass_scalar_ok(c, one) != YES)
		return(host_fail("k = 1"));
	memset(one, 0, n);
	if(mp_crypto_weierstrass_scalar_ok(c, one) != NO)
		return(host_fail("k = 0"));
	{
		mp_crypto_lock_t bn = mp_crypto_bn_enter();

		mp_crypto_bn_to_be(order, n, c->n, c->words);
		mp_crypto_bn_leave(bn);
	}
	if(mp_crypto_weierstrass_scalar_ok(c, order) != NO)
		return(host_fail("k = n"));
	{
		mp_crypto_lock_t bn = mp_crypto_bn_enter();

		mp_crypto_bn_copy(nm1, c->n, c->words);
		nm1[0] -= 1;
		mp_crypto_bn_to_be(order, n, nm1, c->words);
		mp_crypto_bn_leave(bn);
	}
	if(mp_crypto_weierstrass_scalar_ok(c, order) != YES)
		return(host_fail("k = n-1"));
	memset(bad, 0xa5, n);
	memset(one, 0xa5, n);
	{
		mp_crypto_lock_t bn = mp_crypto_bn_enter();

		mp_crypto_bn_to_be(order, n, c->n, c->words);
		mp_crypto_bn_leave(bn);
	}
	if(mp_crypto_weierstrass_mul_public(c, order, n, gx, gy, bad, one) != NO)
		return(host_fail("nG"));
	for(i = 0; i < n; i++)
		if(bad[i] != 0xa5 || one[i] != 0xa5)
			return(host_fail("nG wrote"));
	mp_crypto_wipe(nm1, sizeof(nm1));
	return(0);
}

/* Generator satisfies y^2 = x^3 + 7. A NULL-a curve still accepts the
 * P-256 generator. That same point is not a secp256k1 point. */
static int secp_field(void) {
	const mp_crypto_weierstrass_curve_t *k1 = mp_crypto_weierstrass_secp256k1();
	const mp_crypto_weierstrass_curve_t *p256 = mp_crypto_weierstrass_p256();
	uint8_t gx[32], gy[32], px[32], py[32];
	uint32_t x[8], y[8], wide[16], x3[8], y2[8], rhs[8];
	mp_crypto_lock_t bn;
	int i;

	if(!k1 || k1->a == NULL || k1->words != 8 || p256->a != NULL)
		return(host_fail("secp a"));
	mp_crypto_weierstrass_base(k1, gx, gy);
	bn = mp_crypto_bn_enter();
	mp_crypto_bn_from_be(x, 8, gx, 32);
	mp_crypto_bn_from_be(y, 8, gy, 32);
	mp_crypto_bn_mul(wide, y, y, 8);
	mp_crypto_bn_mod(y2, wide, 16, k1->p, 8);
	mp_crypto_bn_mul(wide, x, x, 8);
	mp_crypto_bn_mod(x3, wide, 16, k1->p, 8);
	mp_crypto_bn_mul(wide, x3, x, 8);
	mp_crypto_bn_mod(x3, wide, 16, k1->p, 8);
	mp_crypto_bn_add_mod(rhs, x3, k1->b, k1->p, 8);
	mp_crypto_bn_leave(bn);
	for(i = 0; i < 8; i++)
		if(y2[i] != rhs[i])
			return(host_fail("secp y^2 = x^3 + 7"));
	if(mp_crypto_weierstrass_affine_ok(k1, gx, gy) != YES)
		return(host_fail("secp G"));
	mp_crypto_weierstrass_base(p256, px, py);
	if(mp_crypto_weierstrass_affine_ok(p256, px, py) != YES)
		return(host_fail("p256 G"));
	if(mp_crypto_weierstrass_affine_ok(k1, px, py) != NO)
		return(host_fail("p256 point as secp"));
	return(0);
}

/* Brainpool a is not -3. G satisfies y^2 = x^3 + a*x + b. */
static int brainpool_field(const mp_crypto_weierstrass_curve_t *c) {
	uint8_t gx[64], gy[64];
	uint32_t x[16], y[16], wide[32], x2[16], x3[16], y2[16], ax[16], rhs[16];
	mp_crypto_lock_t bn;
	int i, n;

	if(!c || c->a == NULL)
		return(host_fail("brainpool a"));
	n = c->words;
	mp_crypto_weierstrass_base(c, gx, gy);
	bn = mp_crypto_bn_enter();
	mp_crypto_bn_from_be(x, n, gx, (unsigned int)c->bytes);
	mp_crypto_bn_from_be(y, n, gy, (unsigned int)c->bytes);
	mp_crypto_bn_mul(wide, y, y, n);
	mp_crypto_bn_mod(y2, wide, n + n, c->p, n);
	mp_crypto_bn_mul(wide, x, x, n);
	mp_crypto_bn_mod(x2, wide, n + n, c->p, n);
	mp_crypto_bn_mul(wide, x2, x, n);
	mp_crypto_bn_mod(x3, wide, n + n, c->p, n);
	mp_crypto_bn_mul(wide, c->a, x, n);
	mp_crypto_bn_mod(ax, wide, n + n, c->p, n);
	mp_crypto_bn_add_mod(rhs, x3, ax, c->p, n);
	mp_crypto_bn_add_mod(rhs, rhs, c->b, c->p, n);
	mp_crypto_bn_leave(bn);
	for(i = 0; i < n; i++)
		if(y2[i] != rhs[i])
			return(host_fail("brainpool y^2 = x^3 + a*x + b"));
	if(mp_crypto_weierstrass_affine_ok(c, gx, gy) != YES)
		return(host_fail("brainpool G"));
	return(0);
}

int main(void) {
	const mp_crypto_weierstrass_curve_t *p256 = mp_crypto_weierstrass_p256();
	const mp_crypto_weierstrass_curve_t *p384 = mp_crypto_weierstrass_p384();
	uint8_t gx[64], gy[64];
	int rc;

	if(p256->words != 8 || p384->words != 12 || p384->words > MP_CRYPTO_WEIERSTRASS_LIMBS)
		return(host_fail("widths"));
	if(p256->a != NULL || p384->a != NULL)
		return(host_fail("nist a"));
	rc = point_checks(p256);
	if(rc)
		return(rc);
	rc = point_checks(p384);
	if(rc)
		return(rc);
	mp_crypto_weierstrass_base(p256, gx, gy);
	if(!expect_mul(p256, 1, gx, gy, 0))
		return(host_fail("p256 1G"));
	if(!expect_mul(p256, 2, p256_2x, p256_2y, 0))
		return(host_fail("p256 2G"));
	if(!expect_mul(p256, 2, p256_2x, p256_2y, 1))
		return(host_fail("p256 secret"));
	if(!expect_mul(p384, 2, p384_2x, p384_2y, 0))
		return(host_fail("p384 2G"));
	if(!expect_mul(p384, 2, p384_2x, p384_2y, 1))
		return(host_fail("p384 secret"));
	rc = secp_field();
	if(rc)
		return(rc);
	{
		const mp_crypto_weierstrass_curve_t *k1 = mp_crypto_weierstrass_secp256k1();

		rc = point_checks(k1);
		if(rc)
			return(rc);
		if(!expect_mul(k1, 2, secp256k1_2x, secp256k1_2y, 0))
			return(host_fail("secp 2G"));
		if(!expect_mul(k1, 2, secp256k1_2x, secp256k1_2y, 1))
			return(host_fail("secp secret"));
	}
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP256R1
	{
		const mp_crypto_weierstrass_curve_t *bp = mp_crypto_weierstrass_brainpoolp256r1();

		if(!bp || bp->words != 8 || bp->words > MP_CRYPTO_WEIERSTRASS_LIMBS)
			return(host_fail("brainpool256 widths"));
		rc = brainpool_field(bp);
		if(rc)
			return(rc);
		rc = point_checks(bp);
		if(rc)
			return(rc);
		if(!expect_mul(bp, 2, bp256_2x, bp256_2y, 0))
			return(host_fail("brainpool256 2G"));
		if(!expect_mul(bp, 2, bp256_2x, bp256_2y, 1))
			return(host_fail("brainpool256 secret"));
	}
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP384R1
	{
		const mp_crypto_weierstrass_curve_t *bp = mp_crypto_weierstrass_brainpoolp384r1();

		if(!bp || bp->words != 12 || bp->words > MP_CRYPTO_WEIERSTRASS_LIMBS)
			return(host_fail("brainpool384 widths"));
		rc = brainpool_field(bp);
		if(rc)
			return(rc);
		rc = point_checks(bp);
		if(rc)
			return(rc);
		if(!expect_mul(bp, 2, bp384_2x, bp384_2y, 0))
			return(host_fail("brainpool384 2G"));
		if(!expect_mul(bp, 2, bp384_2x, bp384_2y, 1))
			return(host_fail("brainpool384 secret"));
	}
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP512R1
	{
		const mp_crypto_weierstrass_curve_t *bp = mp_crypto_weierstrass_brainpoolp512r1();

		if(!bp || bp->words != 16 || bp->words > MP_CRYPTO_WEIERSTRASS_LIMBS)
			return(host_fail("brainpool512 widths"));
		rc = brainpool_field(bp);
		if(rc)
			return(rc);
		rc = point_checks(bp);
		if(rc)
			return(rc);
		if(!expect_mul(bp, 2, bp512_2x, bp512_2y, 0))
			return(host_fail("brainpool512 2G"));
		if(!expect_mul(bp, 2, bp512_2x, bp512_2y, 1))
			return(host_fail("brainpool512 secret"));
	}
#endif
#ifdef MP_CRYPTO_SCA
	{
		uint8_t sc[32], ox[32], oy[32];

		put_small(sc, 32, 2);
		memset(ox, 0xa5, 32);
		memset(oy, 0xa5, 32);
		test_mask_entropy_fail = 1;
		if(mp_crypto_weierstrass_mul_secret(p256, sc, 32, gx, gy, ox, oy) != NO)
			return(host_fail("entropy"));
		if(ox[0] != 0xa5 || oy[0] != 0xa5)
			return(host_fail("entropy wrote"));
		test_mask_entropy_fail = 0;
	}
#endif
	host_report("weierstrass");
	return(0);
}
