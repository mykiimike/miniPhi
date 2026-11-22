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

/* Host test of the hardware path with a simulated engine: a block the
 * engine refuses, in place or not, comes out of the software cipher with
 * the FIPS 197 result; a block the engine takes is the engine's. Not
 * linked into the firmware. */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER_AES
#define SUPPORT_COMMON_CRYPTO_CT
#define MP_CRYPTO_AES_BITS 256
#define MP_ARCH_AES
#include <mp.h>
#include <crypto/aes.h>
#include <hostcrypto.h>

static int engineFails;
static int engineCalls;

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

mp_bool_t mp_arch_aes_init(mp_arch_aes_t *hw, const void *key, unsigned int keylen) {
	if(keylen != 16 && keylen != 32)
		return(NO);
	memcpy(hw->key, key, keylen);
	hw->keylen = keylen;
	hw->failed = 0;
	return(YES);
}

static mp_bool_t _engine(mp_arch_aes_t *hw, uint8_t *out) {
	engineCalls++;
	if(engineFails || hw->failed) {
		hw->failed = 1;
		return(NO);
	}
	memset(out, 0xAA, 16);
	return(YES);
}

mp_bool_t mp_arch_aes_update_block(mp_arch_aes_t *hw, const void *in, unsigned int inlen, uint8_t *out) {
	(void)in;
	(void)inlen;
	return(_engine(hw, out));
}

mp_bool_t mp_arch_aes_update_block_inv(mp_arch_aes_t *hw, const void *in, unsigned int inlen, uint8_t *out) {
	(void)in;
	(void)inlen;
	return(_engine(hw, out));
}

#include "../aes.c"

/* FIPS 197 appendix C.1 and C.3 */
static const uint8_t pt[16] = { 0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff };
static const uint8_t k128[16] = { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f };
static const uint8_t c128[16] = { 0x69, 0xc4, 0xe0, 0xd8, 0x6a, 0x7b, 0x04, 0x30, 0xd8, 0xcd, 0xb7, 0x80, 0x70, 0xb4, 0xc5, 0x5a };
static const uint8_t c256[16] = { 0x8e, 0xa2, 0xb7, 0xca, 0x51, 0x67, 0x45, 0xbf, 0xea, 0xfc, 0x49, 0x90, 0x4b, 0x49, 0x60, 0x89 };

int main(void) {
	uint8_t k256[32], out[16], buf[16];
	mp_crypto_aes_t ctx;
	unsigned int i;

	for(i = 0; i < 32; i++)
		k256[i] = (uint8_t)i;

	engineFails = 0;
#if defined(MP_CRYPTO_SCA) && !defined(MP_ARCH_AES_SCA)
	(void)buf;
	/* The accelerator is not a masked engine, so the context stays on the shares. */
	if(mp_crypto_aes_init(&ctx, k128, 16) != TRUE || ctx.onHardware)
		return(host_fail("aes sca ignores hw"));
	if(mp_crypto_aes_update_block(&ctx, pt, 16, out) != 16 || memcmp(out, c128, 16) || engineCalls != 0)
		return(host_fail("aes sca software block"));
	if(mp_crypto_aes_update_block_inv(&ctx, c128, 16, out) != 16 || memcmp(out, pt, 16))
		return(host_fail("aes sca software inv"));
	mp_crypto_aes_free(&ctx);
	if(mp_crypto_aes_init(&ctx, k256, 32) != TRUE || mp_crypto_aes_update_block(&ctx, pt, 16, out) != 16 || memcmp(out, c256, 16))
		return(host_fail("aes-256 sca software"));
	mp_crypto_aes_free(&ctx);
	return(0);
#else
	if(mp_crypto_aes_init(&ctx, k128, 16) != TRUE || !ctx.onHardware)
		return(host_fail("aes hw init"));
	if(mp_crypto_aes_update_block(&ctx, pt, 16, out) != 16 || out[0] != 0xAA || engineCalls != 1)
		return(host_fail("aes hw block taken"));

	engineFails = 1;
	if(mp_crypto_aes_update_block(&ctx, pt, 16, out) != 16 || memcmp(out, c128, 16))
		return(host_fail("aes hw refused, software encrypt"));
	memcpy(buf, pt, 16);
	if(mp_crypto_aes_update_block(&ctx, buf, 16, buf) != 16 || memcmp(buf, c128, 16))
		return(host_fail("aes hw refused, software encrypt in place"));
	if(mp_crypto_aes_update_block_inv(&ctx, buf, 16, buf) != 16 || memcmp(buf, pt, 16))
		return(host_fail("aes hw refused, software decrypt in place"));

	/* a latched engine stays refused even once it would work again */
	engineFails = 0;
	if(mp_crypto_aes_update_block(&ctx, pt, 16, out) != 16 || memcmp(out, c128, 16))
		return(host_fail("aes hw latched"));
	mp_crypto_aes_free(&ctx);

	engineFails = 1;
	if(mp_crypto_aes_init(&ctx, k256, 32) != TRUE || mp_crypto_aes_update_block(&ctx, pt, 16, out) != 16 || memcmp(out, c256, 16))
		return(host_fail("aes-256 hw refused, software"));
	mp_crypto_aes_free(&ctx);
	return(0);
#endif
}
