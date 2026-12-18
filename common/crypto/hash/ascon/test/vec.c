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

/* Host vectors. Not linked into the firmware.
 * Includes ascon_hash.c (and the shared permutation) for ctlint.
 * Digests are NIST SP 800-232 / ascon-c LWC_HASH, LWC_XOF and LWC_CXOF. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_PERMUTATION_ASCON
#define SUPPORT_COMMON_CRYPTO_HASH_ASCON
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include "../ascon_hash.h"

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../permutation/ascon/asconp.c"
#include "../ascon_hash.c"

static int fail(const char *what) {
	fprintf(stderr, "ascon-hash %s\n", what);
	return(1);
}

static int hex(uint8_t *out, unsigned int cap, const char *s) {
	unsigned int n = 0;

	while(s[0] && s[1]) {
		unsigned int v;

		if(n >= cap)
			return(-1);
		if(sscanf(s, "%02x", &v) != 1)
			return(-1);
		out[n++] = (uint8_t)v;
		s += 2;
	}
	return((int)n);
}

static int same(const uint8_t *a, const uint8_t *b, unsigned int n) {
	return(memcmp(a, b, n) == 0);
}

static int hash_one(const uint8_t *msg, unsigned int n, const char *expect) {
	uint8_t out[32], want[32], piece[32];
	mp_crypto_ascon_hash_t ctx;
	unsigned int off;

	if(hex(want, 32, expect) != 32)
		return(fail("hex"));
	memset(out, 0xa5, sizeof(out));
	if(mp_crypto_ascon_hash256(n ? msg : NULL, n, out) != TRUE || !same(out, want, 32))
		return(fail("oneshot"));
	mp_crypto_ascon_hash256_init(&ctx);
	off = 0;
	while(off < n) {
		unsigned int step = 1u + (off % 7u);

		if(step > n - off)
			step = n - off;
		if(mp_crypto_ascon_hash256_update(&ctx, msg + off, step) != TRUE)
			return(fail("update"));
		off += step;
	}
	memset(piece, 0xa5, sizeof(piece));
	if(mp_crypto_ascon_hash256_final(&ctx, piece) != TRUE || !same(piece, want, 32))
		return(fail("stream"));
	if(mp_crypto_ascon_hash256_final(&ctx, piece) != FALSE)
		return(fail("refinal"));
	if(!same(piece, want, 32))
		return(fail("refinal-wrote"));
	return(0);
}

static int xof_one(const uint8_t *msg, unsigned int n, const char *expect) {
	uint8_t out[64], want[64], a[8];
	mp_crypto_ascon_hash_t ctx;
	int elen = hex(want, 64, expect);
	unsigned int i;

	if(elen < 1)
		return(fail("xof-hex"));
	if(mp_crypto_ascon_xof128(n ? msg : NULL, n, out, (uint64_t)elen) != TRUE || !same(out, want, (unsigned int)elen))
		return(fail("xof"));
	mp_crypto_ascon_xof128_init(&ctx);
	if(mp_crypto_ascon_xof128_absorb(&ctx, n ? msg : NULL, n) != TRUE)
		return(fail("xof-absorb"));
	if(mp_crypto_ascon_xof128_squeeze(&ctx, NULL, 0) != TRUE)
		return(fail("xof-zero"));
	if(mp_crypto_ascon_xof128_absorb(&ctx, NULL, 0) != TRUE)
		return(fail("xof-still-absorb"));
	i = 0;
	while(i < (unsigned int)elen) {
		unsigned int step = (i == 0) ? 1u : 7u;

		if(step > (unsigned int)elen - i)
			step = (unsigned int)elen - i;
		if(mp_crypto_ascon_xof128_squeeze(&ctx, out + i, step) != TRUE)
			return(fail("xof-piece"));
		i += step;
	}
	if(!same(out, want, (unsigned int)elen))
		return(fail("xof-stream"));
	if((unsigned int)elen >= 8u) {
		if(mp_crypto_ascon_xof128(n ? msg : NULL, n, a, 8) != TRUE || !same(a, want, 8))
			return(fail("xof-prefix"));
	}
	if(mp_crypto_ascon_xof128_absorb(&ctx, "x", 1) != FALSE)
		return(fail("xof-after"));
	mp_crypto_ascon_hash_clear(&ctx);
	return(0);
}

int main(void) {
	uint8_t msg[16], out[64], mark[64];
	unsigned int i;
	const char *hash_empty = "0b3be5850f2f6b98caf29f8fdea89b64a1fa70aa249b8f839bd53baa304d92b2";
	const char *hash1 = "0728621035af3ed2bca03bf6fde900f9456f5330e4b5ee23e7f6a1e70291bc80";
	const char *hash7 = "3e4d273ba69b3b9c53216107e88b75cdbeedbcbf8faf0219c3928ab62b116577";
	const char *hash8 = "b88e497ae8e6fb641b87ef622eb8f2fca0ed95383f7ffebe167acf1099ba764f";
	const char *hash9 = "94269c30e0296e1ec86655041841823efa1927f520fd58c8e9bce6197878c1a6";
	const char *hello = "c1beebe1251d562c4526d6b947cefb932998499424f6cd186e764aa0a36cddb7";
	const char *xof_empty = "473d5e6164f58b39dfd84aacdb8ae42ec2d91fed33388ee0d960d9b3993295c6ad77855a5d3b13fe6ad9e6098988373af7d0956d05a8f1665d2c67d1a3ad10ff";
	const char *xof00 = "51430e0438ecdf642b393630d977625f5f337656ba58ab1e960784ac32a16e0d446405551f5469384f8ea283cf12e64fa72c426bfebaea3aa1529e2c4ab23a2f";
	const char *cxof_empty = "4f50159ef70bb3dad8807e034eaebd44c4fa2cbbc8cf1f05511ab66cdcc529905ca12083fc186ad899b270b1473dc5f7ec88d1052082dcdfe69fb75d269e7b74";
	const char *cxof_z = "0c93a483e7d574d49fe52cce03ee646117977d57a8aa57704ab4daf44b501430ff6ac11a5d1fd6f2154b5c65728268270c8bb578508487b8965718ada6272fd6";
	static const uint8_t z10 = 0x10;

	if(hash_one(NULL, 0, hash_empty))
		return(1);
	msg[0] = 0;
	if(hash_one(msg, 1, hash1))
		return(1);
	for(i = 0; i < 9u; i++)
		msg[i] = (uint8_t)i;
	if(hash_one(msg, 7, hash7) || hash_one(msg, 8, hash8) || hash_one(msg, 9, hash9))
		return(1);
	if(hash_one((const uint8_t *)"Hello", 5, hello))
		return(1);

	if(xof_one(NULL, 0, xof_empty))
		return(1);
	msg[0] = 0;
	if(xof_one(msg, 1, xof00))
		return(1);
	if(hex(msg, 4, "23cbd8d5") != 4)
		return(fail("short-hex"));
	if(mp_crypto_ascon_xof128(msg, 4, out, 1) != TRUE || out[0] != 0xfc)
		return(fail("xof-fc"));
	if(mp_crypto_ascon_xof128(NULL, 0, out, 0) != FALSE)
		return(fail("xof-empty-out"));

	if(hex(out, 64, cxof_empty) != 64)
		return(fail("cxof-hex"));
	if(mp_crypto_ascon_cxof128(NULL, 0, NULL, 0, mark, 64) != TRUE || !same(mark, out, 64))
		return(fail("cxof-empty"));
	if(hex(out, 64, cxof_z) != 64)
		return(fail("cxof-z-hex"));
	if(mp_crypto_ascon_cxof128(&z10, 1, NULL, 0, mark, 64) != TRUE || !same(mark, out, 64))
		return(fail("cxof-z"));
	{
		mp_crypto_ascon_hash_t ctx;
		uint8_t a[8], b[8];

		if(mp_crypto_ascon_cxof128_init(&ctx, NULL, 257) != FALSE)
			return(fail("zlen"));
		if(mp_crypto_ascon_cxof128_absorb(&ctx, msg, 1) != FALSE)
			return(fail("zlen-live"));
		if(mp_crypto_ascon_cxof128((const uint8_t *)"context-A", 9, msg, 4, a, 8) != TRUE)
			return(fail("dom-a"));
		if(mp_crypto_ascon_cxof128((const uint8_t *)"context-B", 9, msg, 4, b, 8) != TRUE)
			return(fail("dom-b"));
		if(same(a, b, 8))
			return(fail("domain"));
	}
	memset(mark, 0xa5, sizeof(mark));
	if(mp_crypto_ascon_hash256(NULL, 1, mark) != FALSE || mark[0] != 0xa5)
		return(fail("null-msg"));
	if(mp_crypto_ascon_hash256(msg, 1, NULL) != FALSE)
		return(fail("null-out"));

#ifdef MP_CRYPTO_SCA
	{
		uint8_t sec[32], pub[32];

		if(mp_crypto_ascon_hash256(NULL, 0, pub) != TRUE)
			return(fail("pub"));
		if(mp_crypto_ascon_hash256_secret(NULL, 0, sec) != TRUE || !same(sec, pub, 32))
			return(fail("secret-empty"));
		if(mp_crypto_ascon_hash256_secret(msg, 9, sec) != TRUE || mp_crypto_ascon_hash256(msg, 9, pub) != TRUE || !same(sec, pub, 32))
			return(fail("secret-msg"));
		memset(sec, 0xa5, sizeof(sec));
		test_mask_entropy_fail = 1;
		if(mp_crypto_ascon_hash256_secret(msg, 9, sec) != FALSE || sec[0] != 0xa5)
			return(fail("entropy"));
		test_mask_entropy_fail = 0;
		if(mp_crypto_ascon_xof128_secret(NULL, 0, sec, 8) != TRUE || mp_crypto_ascon_xof128(NULL, 0, pub, 8) != TRUE || !same(sec, pub, 8))
			return(fail("secret-xof"));
		if(mp_crypto_ascon_cxof128_secret(&z10, 1, NULL, 0, sec, 8) != TRUE || mp_crypto_ascon_cxof128(&z10, 1, NULL, 0, pub, 8) != TRUE || !same(sec, pub, 8))
			return(fail("secret-cxof"));
	}
#endif
	return(0);
}
