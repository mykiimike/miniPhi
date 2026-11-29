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


/* Host test of the hardware path with a simulated engine laid out like the
 * ESP32 one: registers in digest byte order, a block that fails stays
 * pending. Whenever the engine stops, the digest still comes out right,
 * from software. Not linked into the firmware. */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHA1
#define SUPPORT_COMMON_CRYPTO_CT
#define MP_ARCH_SHA1
#include <mp.h>
#include <crypto/sha1.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include "../sha1.c"

#define W 5

static int engineRefuse;
static long engineLeft = -1;
static long engineBlocks;

mp_bool_t mp_arch_sha1_init(mp_arch_sha1_t *hw) {
	if(engineRefuse)
		return(NO);
	memset(hw, 0, sizeof(*hw));
	return(YES);
}

static int _engine(mp_arch_sha1_t *hw) {
	uint32_t s[W];
	int i;

	if(hw->failed || engineLeft == 0) {
		hw->failed = 1;
		return(0);
	}
	if(engineLeft > 0)
		engineLeft--;
	if(hw->started)
		for(i = 0; i < W; i++)
			s[i] = __builtin_bswap32(hw->hash[i]);
	else
		memcpy(s, _sha1_iv, sizeof(s));
	_sha1_block(s, hw->block);
	for(i = 0; i < W; i++)
		hw->hash[i] = __builtin_bswap32(s[i]);
	hw->started = 1;
	hw->used = 0;
	engineBlocks++;
	return(1);
}

unsigned int mp_arch_sha1_update(mp_arch_sha1_t *hw, const uint8_t *data, unsigned int size) {
	unsigned int n, done = 0;

	if(hw->failed)
		return(0);
	while(size) {
		n = 64 - hw->used;
		if(n > size)
			n = size;
		memcpy(hw->block + hw->used, data, n);
		hw->used += n;
		hw->bytes += n;
		data += n;
		size -= n;
		done += n;
		if(hw->used == 64 && !_engine(hw))
			return(done);
	}
	return(done);
}

mp_bool_t mp_arch_sha1_export(mp_arch_sha1_t *hw, uint32_t state[W], uint64_t *bytes, uint8_t block[64], unsigned int *used) {
	mp_bool_t started = hw->started ? YES : NO;
	int i;

	if(started)
		for(i = 0; i < W; i++)
			state[i] = __builtin_bswap32(hw->hash[i]);
	*bytes = hw->bytes;
	*used = hw->used;
	memcpy(block, hw->block, hw->used);
	memset(hw, 0, sizeof(*hw));
	return(started);
}

static void digest(int refuse, long left, const uint8_t *m, unsigned int len, unsigned int chunk, uint8_t *out) {
	mp_crypto_sha1_t ctx;
	unsigned int off, n;

	engineRefuse = refuse;
	engineLeft = left;
	mp_crypto_sha1_init(&ctx);
	for(off = 0; off < len; off += n) {
		n = len - off < chunk ? len - off : chunk;
		mp_crypto_sha1_update(&ctx, m + off, n);
	}
	mp_crypto_sha1_final(&ctx, out);
}

static const char abc[] = "abc";
static const char two[] = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
/* FIPS 180-4 examples */
static const uint8_t kAbc[] = { 0xa9, 0x99, 0x3e, 0x36, 0x47, 0x06, 0x81, 0x6a, 0xba, 0x3e, 0x25, 0x71, 0x78, 0x50, 0xc2, 0x6c, 0x9c, 0xd0, 0xd8, 0x9d };
static const uint8_t kTwo[] = { 0x84, 0x98, 0x3e, 0x44, 0x1c, 0x3b, 0xd2, 0x6e, 0xba, 0xae, 0x4a, 0xa1, 0xf9, 0x51, 0x29, 0xe5, 0xe5, 0x46, 0x70, 0xf1 };
static const uint8_t kMillion[] = { 0x34, 0xaa, 0x97, 0x3c, 0xd4, 0xc4, 0xda, 0xa4, 0xf6, 0x1e, 0xeb, 0x2b, 0xdb, 0xad, 0x27, 0x31, 0x65, 0x34, 0x01, 0x6f };

int main(void) {
	static uint8_t m[1000];
	uint8_t ref[MP_CRYPTO_SHA1_SIZE], out[MP_CRYPTO_SHA1_SIZE];
	static const unsigned int chunks[] = { 1, 7, 63, 64, 65, 200, 1000 };
	unsigned int c, len;
	long k;
	mp_crypto_sha1_t ctx;
	int i;

	digest(0, -1, (const uint8_t *)abc, 3, 3, out);
	if(memcmp(out, kAbc, sizeof(out)))
		return(host_fail("sha1 hw abc"));
	digest(0, -1, (const uint8_t *)two, 56, 56, out);
	if(memcmp(out, kTwo, sizeof(out)))
		return(host_fail("sha1 hw two blocks"));

	/* a million 'a', the engine dies at block 7000 of 15625 */
	memset(m, 'a', sizeof(m));
	engineLeft = 7000;
	engineBlocks = 0;
	mp_crypto_sha1_init(&ctx);
	for(i = 0; i < 1000; i++)
		mp_crypto_sha1_update(&ctx, m, 1000);
	mp_crypto_sha1_final(&ctx, out);
	if(memcmp(out, kMillion, sizeof(out)) || engineBlocks != 7000)
		return(host_fail("sha1 hw million a, engine lost midway"));

	host_fill(m, sizeof(m));
	for(len = 0; len <= 300; len += 37) {
		digest(1, -1, m, len, len ? len : 1, ref);
		for(c = 0; c < sizeof(chunks) / sizeof(chunks[0]); c++)
			for(k = 0; k <= (long)(len / 64) + 1; k++) {
				digest(0, k, m, len, chunks[c], out);
				if(memcmp(out, ref, sizeof(out)))
					return(host_fail("sha1 hw failure after k blocks"));
			}
	}

	/* the engine refuses at init */
	digest(1, -1, (const uint8_t *)abc, 3, 3, out);
	if(memcmp(out, kAbc, sizeof(out)))
		return(host_fail("sha1 hw refused at init"));
	return(0);
}
