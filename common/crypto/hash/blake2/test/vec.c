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

/* Host vectors. Not linked into the firmware. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/blake2s.h>
#include <hostcrypto.h>
#include "vectors_ref.h"

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include <crypto/ct.h>
#include "../../../ct/ct.c"
#include "../blake2s.c"

static const uint8_t *keyed;

static void init(void *c) {
	if(keyed)
		mp_crypto_blake2s_init_key(c, keyed, 3);
	else
		mp_crypto_blake2s_init(c);
}

static void update(void *c, const void *p, unsigned int n) {
	mp_crypto_blake2s_update(c, p, n);
}

static void final(void *c, uint8_t *d) {
	mp_crypto_blake2s_final(c, d);
}

static void shot(const void *p, unsigned int n, uint8_t *d) {
	mp_crypto_blake2s_t ctx;

	init(&ctx);
	update(&ctx, p, n);
	final(&ctx, d);
}

int main(void) {
	unsigned int i;
	uint8_t dig[32];
	mp_crypto_blake2s_t ctx;
	static const uint8_t key[3] = { 'k', 'e', 'y' };

	for(i = 0; i < B2_COUNT; i++) {
		const uint8_t *k = b2_at(i, 1);

		keyed = b2_vec[i].n[1] ? k : NULL;
		shot(b2_at(i, 0), b2_vec[i].n[0], dig);
		if(b2_vec[i].n[2] != 32 || !host_mem(dig, b2_at(i, 2), 32)) {
			fprintf(stderr, "blake2s %u\n", b2_vec[i].id);
			return(1);
		}
		host_valid_n++;
	}
	keyed = NULL;
	if(host_chunk("blake2s", MP_CRYPTO_BLAKE2S_BLOCK, 32, &ctx, init, update, final, shot))
		return(1);
	keyed = key;
	if(host_chunk("blake2s-key", MP_CRYPTO_BLAKE2S_BLOCK, 32, &ctx, init, update, final, shot))
		return(1);
	{
		uint8_t k32[32];
		uint8_t dig2[32];
		uint8_t held[32];
		mp_crypto_blake2s_t ctx2;

		memset(k32, 0x11, sizeof(k32));
		if(mp_crypto_blake2s_init_key(&ctx, k32, 32) != TRUE)
			return(host_fail("blake2s key32"));
		if(mp_crypto_blake2s_update(&ctx, "abc", 3) != TRUE || mp_crypto_blake2s_final(&ctx, dig) != TRUE)
			return(host_fail("blake2s key32"));
		if(mp_crypto_blake2s_init_key(&ctx2, k32, 32) != TRUE)
			return(host_fail("blake2s key32"));
		if(mp_crypto_blake2s_update(&ctx2, "abc", 3) != TRUE || mp_crypto_blake2s_final(&ctx2, dig2) != TRUE)
			return(host_fail("blake2s key32"));
		if(memcmp(dig, dig2, 32) != 0)
			return(host_fail("blake2s key32"));
		mp_crypto_blake2s_init(&ctx);
		if(mp_crypto_blake2s_update(&ctx, "abc", 3) != TRUE || mp_crypto_blake2s_final(&ctx, dig2) != TRUE)
			return(host_fail("blake2s key32"));
		if(memcmp(dig, dig2, 32) == 0)
			return(host_fail("blake2s key32"));
		memset(held, 0xa5, sizeof(held));
		if(mp_crypto_blake2s_update(&ctx, "abc", 3) != FALSE)
			return(host_fail("blake2s finished"));
		if(mp_crypto_blake2s_final(&ctx, held) != FALSE || held[0] != 0xa5)
			return(host_fail("blake2s finished"));
		if(mp_crypto_blake2s_init_key(&ctx, "key", 3) != TRUE)
			return(host_fail("blake2s finished key"));
		if(mp_crypto_blake2s_update(&ctx, "abc", 3) != TRUE || mp_crypto_blake2s_final(&ctx, dig) != TRUE)
			return(host_fail("blake2s finished key"));
		if(!host_mem(dig, b2_at(2, 2), 32))
			return(host_fail("blake2s finished key"));
		memset(held, 0xa5, sizeof(held));
		if(mp_crypto_blake2s_update(&ctx, "abc", 3) != FALSE)
			return(host_fail("blake2s finished key"));
		if(mp_crypto_blake2s_final(&ctx, held) != FALSE || held[0] != 0xa5)
			return(host_fail("blake2s finished key"));
		if(mp_crypto_blake2s_init_key(&ctx, k32, 33) != FALSE)
			return(host_fail("blake2s long key"));
		memset(held, 0xa5, sizeof(held));
		if(mp_crypto_blake2s_update(&ctx, "abc", 3) != FALSE)
			return(host_fail("blake2s long key"));
		if(mp_crypto_blake2s_final(&ctx, held) != FALSE || held[0] != 0xa5)
			return(host_fail("blake2s long key"));
		mp_crypto_blake2s_init(&ctx);
		if(mp_crypto_blake2s_final(&ctx, dig) != TRUE || !host_mem(dig, b2_at(0, 2), 32))
			return(host_fail("blake2s long key"));
		if(mp_crypto_blake2s_init_key(&ctx, NULL, 16) != FALSE)
			return(host_fail("blake2s null key"));
		memset(held, 0xa5, sizeof(held));
		if(mp_crypto_blake2s_update(&ctx, "abc", 3) != FALSE)
			return(host_fail("blake2s null key"));
		if(mp_crypto_blake2s_final(&ctx, held) != FALSE || held[0] != 0xa5)
			return(host_fail("blake2s null key"));
		if(mp_crypto_blake2s_init_key(&ctx, k32, 0) != TRUE)
			return(host_fail("blake2s zero key"));
		if(mp_crypto_blake2s_final(&ctx, dig) != TRUE || !host_mem(dig, b2_at(0, 2), 32))
			return(host_fail("blake2s zero key"));
		memset(k32, 0xa5, sizeof(k32));
		if(mp_crypto_blake2s_init_key(&ctx, k32, 32) != TRUE)
			return(host_fail("blake2s reinit"));
		mp_crypto_blake2s_init(&ctx);
		for(i = 0; i < MP_CRYPTO_BLAKE2S_BLOCK; i++) {
			if(ctx.block[i] != 0)
				return(host_fail("blake2s reinit"));
		}
		if(mp_crypto_blake2s_final(&ctx, dig) != TRUE || !host_mem(dig, b2_at(0, 2), 32))
			return(host_fail("blake2s reinit"));
		mp_crypto_blake2s_init(&ctx);
		if(mp_crypto_blake2s_update(&ctx, NULL, 4) != FALSE)
			return(host_fail("blake2s null data"));
		if(mp_crypto_blake2s_update(&ctx, "abc", 3) != TRUE)
			return(host_fail("blake2s null data"));
		if(mp_crypto_blake2s_final(&ctx, NULL) != FALSE)
			return(host_fail("blake2s null digest"));
		if(mp_crypto_blake2s_final(&ctx, ctx.block) != FALSE)
			return(host_fail("blake2s digest overlaps context"));
		if(mp_crypto_blake2s_final(&ctx, dig) != TRUE || !host_mem(dig, b2_at(1, 2), 32))
			return(host_fail("blake2s null digest"));
		memset(dig, 0xa5, sizeof(dig));
		if(mp_crypto_blake2s(NULL, 4, dig) != FALSE || dig[0] != 0xa5)
			return(host_fail("blake2s shot"));
		if(mp_crypto_blake2s("abc", 3, NULL) != FALSE)
			return(host_fail("blake2s shot"));
		if(mp_crypto_blake2s("abc", 3, dig) != TRUE || !host_mem(dig, b2_at(1, 2), 32))
			return(host_fail("blake2s shot"));
		mp_crypto_blake2s_init(&ctx);
		ctx.count = UINT64_MAX - 16u;
		ctx.used = 32;
		memset(ctx.block, 1, 32);
		memset(dig, 0xa5, sizeof(dig));
		if(mp_crypto_blake2s_final(&ctx, dig) != FALSE || dig[0] != 0xa5)
			return(host_fail("blake2s length"));
		if(mp_crypto_blake2s_update(&ctx, "a", 1) != FALSE)
			return(host_fail("blake2s length"));
		mp_crypto_blake2s_init(&ctx);
		ctx.count = UINT64_MAX - 63u;
		ctx.used = MP_CRYPTO_BLAKE2S_BLOCK;
		memset(ctx.block, 2, MP_CRYPTO_BLAKE2S_BLOCK);
		if(mp_crypto_blake2s_update(&ctx, "a", 1) != FALSE)
			return(host_fail("blake2s length"));
		host_invalid_n += 6;
		mp_crypto_wipe(k32, sizeof(k32));
	}
#ifdef MP_CRYPTO_SCA
	{
		uint8_t k32[32];
		uint8_t dig2[32];
		mp_crypto_blake2s_t ctx2;

		test_mask_entropy_fail = 1;
		keyed = NULL;
		if(mp_crypto_blake2s("", 0, dig) != TRUE || !host_mem(dig, b2_at(0, 2), 32))
			return(host_fail("blake2s unkeyed entropy"));
		memset(k32, 0x5a, sizeof(k32));
		if(mp_crypto_blake2s_init_key(&ctx, k32, 32) != FALSE)
			return(host_fail("blake2s entropy init"));
		memset(dig, 0xa5, sizeof(dig));
		if(mp_crypto_blake2s_update(&ctx, "abc", 3) != FALSE)
			return(host_fail("blake2s entropy update"));
		if(mp_crypto_blake2s_final(&ctx, dig) != FALSE || dig[0] != 0xa5)
			return(host_fail("blake2s entropy final"));
		test_mask_entropy_fail = 0;
		if(mp_crypto_blake2s_init_key(&ctx, k32, 32) != TRUE)
			return(host_fail("blake2s entropy restore"));
		test_mask_entropy_fail = 1;
		if(mp_crypto_blake2s_update(&ctx, "abc", 3) != FALSE)
			return(host_fail("blake2s entropy absorb"));
		test_mask_entropy_fail = 0;
		if(mp_crypto_blake2s_update(&ctx, "abc", 3) != TRUE || mp_crypto_blake2s_final(&ctx, dig) != TRUE)
			return(host_fail("blake2s entropy resume"));
		if(mp_crypto_blake2s_init_key(&ctx2, k32, 32) != TRUE)
			return(host_fail("blake2s entropy resume"));
		if(mp_crypto_blake2s_update(&ctx2, "abc", 3) != TRUE || mp_crypto_blake2s_final(&ctx2, dig2) != TRUE)
			return(host_fail("blake2s entropy resume"));
		if(memcmp(dig, dig2, 32) != 0)
			return(host_fail("blake2s entropy resume"));
		host_invalid_n += 2;
		{
			uint8_t keyb[32], msg[100];
			uint8_t k0[32], k1[32], m0[100], m1[100];
			uint8_t dig2b[32], s0[32], s1[32], held[32];
			unsigned int n;

			for(n = 0; n < 32; n++)
				keyb[n] = (uint8_t)(0x30u + n);
			for(n = 0; n < 100; n++)
				msg[n] = (uint8_t)(0x41u + (n % 26u));
			if(mp_crypto_blake2s_init_key(&ctx, keyb, 32) != TRUE)
				return(host_fail("blake2s shares"));
			if(mp_crypto_blake2s_update(&ctx, msg, 100) != TRUE || mp_crypto_blake2s_final(&ctx, dig) != TRUE)
				return(host_fail("blake2s shares"));
			memcpy(k0, keyb, 32);
			if(mp_crypto_blake2s_init_key_shares(&ctx, k0, NULL, 32) != FALSE)
				return(host_fail("blake2s shares raw"));
			if(memcmp(k0, keyb, 32) != 0)
				return(host_fail("blake2s shares raw"));
			memset(held, 0xa5, sizeof(held));
			if(mp_crypto_blake2s_update(&ctx, msg, 8) != FALSE)
				return(host_fail("blake2s shares raw"));
			if(mp_crypto_blake2s_final(&ctx, held) != FALSE || held[0] != 0xa5)
				return(host_fail("blake2s shares raw"));
			for(n = 0; n < 32; n++) {
				k1[n] = (uint8_t)(n * 19u + 7u);
				k0[n] = (uint8_t)(keyb[n] ^ k1[n]);
			}
			for(n = 0; n < 100; n++) {
				m1[n] = (uint8_t)(0x5au + n);
				m0[n] = (uint8_t)(msg[n] ^ m1[n]);
			}
			{
				uint8_t k0save[32], k1save[32];

				memcpy(k0save, k0, 32);
				memcpy(k1save, k1, 32);
				if(mp_crypto_blake2s_init_key_shares(&ctx, k0, k1, 32) != TRUE)
					return(host_fail("blake2s shares split"));
				if(memcmp(k0, k0save, 32) != 0 || memcmp(k1, k1save, 32) != 0)
					return(host_fail("blake2s shares split"));
			}
			if(mp_crypto_blake2s_update_shares(&ctx, m0, m1, 64) != TRUE)
				return(host_fail("blake2s shares split"));
			if(mp_crypto_blake2s_update_shares(&ctx, m0 + 64, m1 + 64, 36) != TRUE)
				return(host_fail("blake2s shares split"));
			if(mp_crypto_blake2s_final_shares(&ctx, s0, s1) != TRUE)
				return(host_fail("blake2s shares split"));
			for(n = 0; n < 32; n++)
				dig2b[n] = (uint8_t)(s0[n] ^ s1[n]);
			if(memcmp(dig, dig2b, 32) != 0)
				return(host_fail("blake2s shares split"));
			memset(held, 0xa5, sizeof(held));
			if(mp_crypto_blake2s_update(&ctx, msg, 8) != FALSE)
				return(host_fail("blake2s shares dead"));
			if(mp_crypto_blake2s_final_shares(&ctx, held, s1) != FALSE || held[0] != 0xa5)
				return(host_fail("blake2s shares dead"));
			if(mp_crypto_blake2s_init_key(&ctx, keyb, 32) != TRUE)
				return(host_fail("blake2s secret"));
			if(mp_crypto_blake2s_update_secret(&ctx, msg, 64) != TRUE)
				return(host_fail("blake2s secret"));
			if(mp_crypto_blake2s_update_secret(&ctx, msg + 64, 36) != TRUE || mp_crypto_blake2s_final(&ctx, dig2b) != TRUE)
				return(host_fail("blake2s secret"));
			if(memcmp(dig, dig2b, 32) != 0)
				return(host_fail("blake2s secret"));
			mp_crypto_blake2s_init(&ctx);
			memset(held, 0xa5, sizeof(held));
			if(mp_crypto_blake2s_update_secret(&ctx, msg, 4) != FALSE)
				return(host_fail("blake2s secret unkeyed"));
			if(mp_crypto_blake2s_final(&ctx, held) != FALSE || held[0] != 0xa5)
				return(host_fail("blake2s secret unkeyed"));
			if(mp_crypto_blake2s_init_key_shares(&ctx, k0, k1, 33) != FALSE)
				return(host_fail("blake2s shares long"));
			if(mp_crypto_blake2s_init_key_shares(&ctx, NULL, k1, 4) != FALSE)
				return(host_fail("blake2s shares null"));
			if(mp_crypto_blake2s_init_key(&ctx, keyb, 32) != TRUE)
				return(host_fail("blake2s shares null out"));
			if(mp_crypto_blake2s_update(&ctx, msg, 8) != TRUE)
				return(host_fail("blake2s shares null out"));
			memset(held, 0xa5, sizeof(held));
			if(mp_crypto_blake2s_final_shares(&ctx, held, NULL) != FALSE || held[0] != 0xa5)
				return(host_fail("blake2s shares null out"));
			if(mp_crypto_blake2s_final(&ctx, held) != FALSE || held[0] != 0xa5)
				return(host_fail("blake2s shares null out"));
			if(mp_crypto_blake2s_init_key(&ctx, keyb, 32) != TRUE)
				return(host_fail("blake2s shares public"));
			if(mp_crypto_blake2s_update_shares(&ctx, msg, NULL, 8) != FALSE)
				return(host_fail("blake2s shares public"));
			if(mp_crypto_blake2s_final(&ctx, held) != FALSE || held[0] != 0xa5)
				return(host_fail("blake2s shares public"));
			if(mp_crypto_blake2s_init_key(&ctx, keyb, 32) != TRUE)
				return(host_fail("blake2s shares overlap"));
			if(mp_crypto_blake2s_update(&ctx, msg, 8) != TRUE)
				return(host_fail("blake2s shares overlap"));
			if(mp_crypto_blake2s_final_shares(&ctx, held, ctx.block) != FALSE || ctx.dead
				|| mp_crypto_blake2s_final_shares(&ctx, ctx.block, held) != FALSE || ctx.dead)
				return(host_fail("blake2s share overlaps context"));
			{
				uint8_t buf[48];

				memset(buf, 0xa5, sizeof(buf));
				if(mp_crypto_blake2s_final_shares(&ctx, buf, buf) != FALSE || buf[0] != 0xa5)
					return(host_fail("blake2s shares overlap"));
				if(mp_crypto_blake2s_init_key(&ctx, keyb, 32) != TRUE)
					return(host_fail("blake2s shares overlap"));
				if(mp_crypto_blake2s_update(&ctx, msg, 8) != TRUE)
					return(host_fail("blake2s shares overlap"));
				memset(buf, 0xa5, sizeof(buf));
				if(mp_crypto_blake2s_final_shares(&ctx, buf, buf + 16) != FALSE || buf[0] != 0xa5)
					return(host_fail("blake2s shares overlap"));
			}
			if(mp_crypto_blake2s_init_key(&ctx, keyb, 32) != TRUE)
				return(host_fail("blake2s length masked"));
			ctx.count = UINT64_MAX - 16u;
			memset(held, 0xa5, sizeof(held));
			if(mp_crypto_blake2s_final(&ctx, held) != FALSE || held[0] != 0xa5)
				return(host_fail("blake2s length masked"));
			host_invalid_n += 3;
			mp_crypto_wipe(keyb, sizeof(keyb));
			mp_crypto_wipe(k0, sizeof(k0));
			mp_crypto_wipe(k1, sizeof(k1));
			mp_crypto_wipe(m0, sizeof(m0));
			mp_crypto_wipe(m1, sizeof(m1));
			mp_crypto_wipe(s0, sizeof(s0));
			mp_crypto_wipe(s1, sizeof(s1));
		}
	}
#endif
	host_report("blake2s");
	return(0);
}
