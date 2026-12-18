/* 1*B encodes as the RFC 8032 / RFC 7748 edwards448 base point. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_ECC_EDWARDS_ED448
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/edwards448.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../../ct/ct.c"
#include "../../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../../bn/bn.c"
#undef _wide
#include "../ed448.c"

static const uint8_t base[57] = {
	0x14, 0xfa, 0x30, 0xf2, 0x5b, 0x79, 0x08, 0x98, 0xad, 0xc8, 0xd7, 0x4e, 0x2c, 0x13, 0xbd, 0xfd,
	0xc4, 0x39, 0x7c, 0xe6, 0x1c, 0xff, 0xd3, 0x3a, 0xd7, 0xc2, 0xa0, 0x05, 0x1e, 0x9c, 0x78, 0x87,
	0x40, 0x98, 0xa3, 0x6c, 0x73, 0x73, 0xea, 0x4b, 0x62, 0xc7, 0xc9, 0x56, 0x37, 0x20, 0x76, 0x88,
	0x24, 0xbc, 0xb6, 0x6e, 0x71, 0x46, 0x3f, 0x69, 0x00,
};

int main(void) {
	mp_crypto_ed448_ws *ws;
	mp_crypto_lock_t key;
	uint8_t s[57], out[57];
	mp_crypto_ed448_ge p;

	memset(s, 0, sizeof(s));
	s[0] = 1;
	key = mp_crypto_ed448_ws_take(&ws);
	mp_crypto_ed448_ready(ws);
	mp_crypto_ed448_scalarmult(ws, &ws->acc, s, &ws->base);
	mp_crypto_ed448_encode(ws, out, &ws->acc);
	if(memcmp(out, base, 57) != 0) {
		fprintf(stderr, "edwards448 base mismatch\n");
		mp_crypto_ed448_ws_give(ws, key);
		return(1);
	}
	if(!mp_crypto_ed448_decode(ws, &p, base)) {
		fprintf(stderr, "edwards448 base decode\n");
		mp_crypto_ed448_ws_give(ws, key);
		return(1);
	}
	mp_crypto_ed448_encode(ws, out, &p);
	mp_crypto_ed448_wipe(ws);
	mp_crypto_ed448_ws_give(ws, key);
	if(memcmp(out, base, 57) != 0) {
		fprintf(stderr, "edwards448 reencode\n");
		return(1);
	}
	return(0);
}
