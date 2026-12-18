/* Host vectors. Not linked into the firmware.
 * RFC 7914 section 12. N=1048576 r=8 needs 1 GiB of V and is skipped
 * when that exceeds MP_CRYPTO_SCRYPT_MEM_MAX. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_KDF_PBKDF2
#define SUPPORT_COMMON_CRYPTO_KDF_SCRYPT
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/pbkdf2.h>
#include <crypto/scrypt.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include <crypto/ct.h>
#include "../../../ct/ct.c"
#include "../../../hash/sha256/sha256.c"
#include "../../../hash/index.c"
#include "../../../mac/hmac/hmac.c"
#include "../../pbkdf2/pbkdf2.c"
#include "../scrypt.c"

/* RFC 7914 section 12, first vector. Empty password and salt. */
static const uint8_t rfc7914_1[64] = {
	0x77, 0xd6, 0x57, 0x62, 0x38, 0x65, 0x7b, 0x20,
	0x3b, 0x19, 0xca, 0x42, 0xc1, 0x8a, 0x04, 0x97,
	0xf1, 0x6b, 0x48, 0x44, 0xe3, 0x07, 0x4a, 0xe8,
	0xdf, 0xdf, 0xfa, 0x3f, 0xed, 0xe2, 0x14, 0x42,
	0xfc, 0xd0, 0x06, 0x9d, 0xed, 0x09, 0x48, 0xf8,
	0x32, 0x6a, 0x75, 0x3a, 0x0f, 0xc8, 0x1f, 0x17,
	0xe8, 0xd3, 0xe0, 0xfb, 0x2e, 0x0d, 0x36, 0x28,
	0xcf, 0x35, 0xe2, 0x0c, 0x38, 0xd1, 0x89, 0x06,
};
#ifndef MP_CRYPTO_SCA
/* RFC 7914 section 12, second vector. */
static const uint8_t rfc7914_2[64] = {
	0xfd, 0xba, 0xbe, 0x1c, 0x9d, 0x34, 0x72, 0x00,
	0x78, 0x56, 0xe7, 0x19, 0x0d, 0x01, 0xe9, 0xfe,
	0x7c, 0x6a, 0xd7, 0xcb, 0xc8, 0x23, 0x78, 0x30,
	0xe7, 0x73, 0x76, 0x63, 0x4b, 0x37, 0x31, 0x62,
	0x2e, 0xaf, 0x30, 0xd9, 0x2e, 0x22, 0xa3, 0x88,
	0x6f, 0xf1, 0x09, 0x27, 0x9d, 0x98, 0x30, 0xda,
	0xc7, 0x27, 0xaf, 0xb9, 0x4a, 0x83, 0xee, 0x6d,
	0x83, 0x60, 0xcb, 0xdf, 0xa2, 0xcc, 0x06, 0x40,
};
#endif
#ifdef MP_CRYPTO_SCA
/* password "password", salt "NaCl", N=32 r=1 p=1, dkLen 64 */
static const uint8_t n32[64] = {
	0x1f, 0x1c, 0x4f, 0x4e, 0xc1, 0xd9, 0xb4, 0xfe,
	0x44, 0xb4, 0x1c, 0x8b, 0x87, 0x33, 0x05, 0x8d,
	0x02, 0x29, 0x66, 0xdc, 0x5f, 0x6a, 0x6a, 0x66,
	0xe3, 0x78, 0x5e, 0x0e, 0x5b, 0x92, 0x6a, 0x06,
	0xab, 0xcd, 0x0c, 0x9b, 0x1a, 0xec, 0xfa, 0xc2,
	0xc6, 0xc1, 0xe4, 0x6e, 0x1a, 0x38, 0xfc, 0x7d,
	0x69, 0x42, 0xf8, 0xec, 0x3c, 0x18, 0x69, 0x47,
	0x63, 0x4c, 0x41, 0x0b, 0xdd, 0x12, 0x76, 0x76,
};
#else
/* RFC 7914 section 12, third vector. Masked Salsa of 16 MiB is slow on the host. */
static const uint8_t rfc7914_3[64] = {
	0x70, 0x23, 0xbd, 0xcb, 0x3a, 0xfd, 0x73, 0x48,
	0x46, 0x1c, 0x06, 0xcd, 0x81, 0xfd, 0x38, 0xeb,
	0xfd, 0xa8, 0xfb, 0xba, 0x90, 0x4f, 0x8e, 0x3e,
	0xa9, 0xb5, 0x43, 0xf6, 0x54, 0x5d, 0xa1, 0xf2,
	0xd5, 0x43, 0x29, 0x55, 0x61, 0x3f, 0x0f, 0xcf,
	0x62, 0xd4, 0x97, 0x05, 0x24, 0x2a, 0x9a, 0xf9,
	0xe6, 0x1e, 0x85, 0xdc, 0x0d, 0x65, 0x1e, 0x40,
	0xdf, 0xcf, 0x01, 0x7b, 0x45, 0x57, 0x58, 0x87,
};
#endif

static int match(const void *pw, unsigned int pwlen, const void *salt, unsigned int saltlen,
	uint32_t N, uint32_t r, uint32_t p, const uint8_t *expect) {
	uint8_t *ws, out[64];
	size_t bytes, align;
	int ok;

	if(mp_crypto_scrypt_workspace(N, r, p, &bytes, &align) != TRUE || align != 8)
		return(0);
	ws = malloc(bytes + 1);
	if(!ws)
		return(0);
	memset(out, 0xa5, sizeof(out));
	ok = mp_crypto_scrypt(pw, pwlen, salt, saltlen, N, r, p, ws + 1, bytes, out, 64) == 64
		&& memcmp(out, expect, 64) == 0;
	free(ws);
	return(ok);
}

int main(void) {
	uint8_t held[64], *ws;
	size_t bytes, align;

	if(!match("", 0, "", 0, 16, 1, 1, rfc7914_1))
		return(host_fail("rfc7914-12-1"));
#ifndef MP_CRYPTO_SCA
	if(!match("password", 8, "NaCl", 4, 1024, 8, 16, rfc7914_2))
		return(host_fail("rfc7914-12-2"));
	if(!match("pleaseletmein", 13, "SodiumChloride", 14, 16384, 8, 1, rfc7914_3))
		return(host_fail("rfc7914-12-3"));
#else
	/* Oblivious Integerify reads every V block. N=32 r=1 keeps that
	 * scan short enough for the host SCA test. */
	if(!match("password", 8, "NaCl", 4, 32, 1, 1, n32))
		return(host_fail("sca n32"));
#endif
	/* RFC 7914 section 12 N=1048576 r=8 is 1 GiB of V, above the default bound. */
	if(mp_crypto_scrypt_workspace(1048576u, 8, 1, &bytes, &align) != FALSE)
		return(host_fail("rfc7914-12-4 bound"));

	if(mp_crypto_scrypt_workspace(16, 1, 1, &bytes, &align) != TRUE)
		return(host_fail("workspace"));
	ws = malloc(bytes);
	if(!ws)
		return(host_fail("malloc"));

	memset(held, 0xa5, sizeof(held));
	if(mp_crypto_scrypt("", 0, "", 0, 15, 1, 1, ws, bytes, held, 64) != 0 || held[0] != 0xa5)
		return(host_fail("N not power of 2"));
	if(mp_crypto_scrypt("", 0, "", 0, 1, 1, 1, ws, bytes, held, 64) != 0 || held[0] != 0xa5)
		return(host_fail("N=1"));
	if(mp_crypto_scrypt("", 0, "", 0, 16, 0, 1, ws, bytes, held, 64) != 0 || held[0] != 0xa5)
		return(host_fail("r=0"));
	if(mp_crypto_scrypt("", 0, "", 0, 16, 1, 1, ws, bytes - 1, held, 64) != 0 || held[0] != 0xa5)
		return(host_fail("workspace too small"));
	if(mp_crypto_scrypt("", 0, "", 0, 16, 1, 1, ws, bytes, held, 0) != 0 || held[0] != 0xa5)
		return(host_fail("dkLen 0"));
	if(mp_crypto_scrypt(NULL, 1, "", 0, 16, 1, 1, ws, bytes, held, 64) != 0 || held[0] != 0xa5)
		return(host_fail("password missing"));
	if(mp_crypto_scrypt("", 0, NULL, 1, 16, 1, 1, ws, bytes, held, 64) != 0 || held[0] != 0xa5)
		return(host_fail("salt missing"));

#ifdef MP_CRYPTO_SCA
	memset(held, 0xa5, sizeof(held));
	test_mask_entropy_fail = 1;
	if(mp_crypto_scrypt("", 0, "", 0, 16, 1, 1, ws, bytes, held, 64) != 0 || held[0] != 0xa5)
		return(host_fail("scrypt entropy"));
	test_mask_entropy_fail = 0;
	if(!match("", 0, "", 0, 16, 1, 1, rfc7914_1))
		return(host_fail("scrypt entropy recover"));
#endif
	free(ws);
	host_report("scrypt");
	return(0);
}
