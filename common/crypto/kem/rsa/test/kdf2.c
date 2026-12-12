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

/* Opt-in KDF2. Not linked into the firmware.
 * z = 383 zero bytes then 0x02. Expected secret is SHA-256(z || 00 00 00 01),
 * produced by:
 *   python3 -c "import hashlib; z=bytes(383)+bytes([2]); print(hashlib.sha256(z+b'\\x00\\x00\\x00\\x01').hexdigest())"
 * The stored-key known answer in the selftest uses the same construction on z = n/3.
 */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_SIGN_RSA
#define SUPPORT_COMMON_CRYPTO_KEM_RSAKEM
#define SUPPORT_COMMON_CRYPTO_RNG
#define MP_CRYPTO_RSA_BITS 3072
#define MP_CRYPTO_RSAKEM_KDF2 1
#define MP_CRYPTO_SELFTEST_RSAKEM
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/rsa.h>
#include <crypto/rsakem.h>
#include <crypto/rng.h>
#include <crypto/selftest.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

static uint32_t _host_rng = 1;

mp_ret_t mp_crypto_rng_bytes(void *out, unsigned int size) {
	uint8_t *p = out;
	unsigned int i;

	for(i = 0; i < size; i++) {
		_host_rng = _host_rng * 1664525u + 1013904223u;
		p[i] = (uint8_t)(_host_rng >> 16);
	}
	return(TRUE);
}

mp_ret_t mp_crypto_rsa_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub) {
	(void)seed;
	(void)seedlen;
	(void)priv;
	(void)pub;
	return(FALSE);
}

#include "../../../hash/sha256/sha256.c"
#include "../../../hash/shake/shake.c"
#include "../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../bn/bn.c"
#undef _wide
#include "../rsa.c"
#define _ss _kat_ss
#include "../../../selftest/kem/rsakem.c"
#undef _ss

/* python3 hashlib.sha256(bytes(383)+bytes([2])+b'\x00\x00\x00\x01') */
static const uint8_t _kdf2_z2[32] = {
	0x27, 0x27, 0x41, 0xfa, 0x8e, 0xb3, 0xa2, 0xac, 0x43, 0x64, 0x01, 0x26,
	0xca, 0xd5, 0xce, 0xbb, 0xa6, 0xdc, 0x89, 0xc9, 0x6d, 0x42, 0xbb, 0x38,
	0x74, 0x54, 0x1e, 0x83, 0x71, 0x4c, 0x28, 0xee,
};

int main(void) {
	uint8_t z[MP_CRYPTO_RSA_MODULUS];
	uint8_t ct[MP_CRYPTO_RSA_MODULUS];
	uint8_t ss[32];
	uint8_t back[32];

	if(mp_crypto_selftest_rsakem() != YES)
		return(host_fail("kdf2 kat"));
	memset(z, 0, sizeof(z));
	z[sizeof(z) - 1] = 2;
	if(mp_crypto_rsakem_encaps(_priv, MP_CRYPTO_RSAKEM_PUB, z, sizeof(z), ss, MP_CRYPTO_RSAKEM_SS, ct, MP_CRYPTO_RSAKEM_CT) != sizeof(ct))
		return(host_fail("kdf2 encaps"));
	if(memcmp(ss, _kdf2_z2, 32) != 0)
		return(host_fail("kdf2 z2"));
	if(mp_crypto_rsakem_decaps((void *)_priv, MP_CRYPTO_RSAKEM_PRIV, ct, sizeof(ct), back, MP_CRYPTO_RSAKEM_SS) != YES || memcmp(back, ss, 32) != 0)
		return(host_fail("kdf2 decaps"));
	host_valid_n++;
	host_report("rsakem kdf2");
	return(0);
}
