/* 1*B encodes as the RFC 8032 base point. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_ECC_EDWARDS_ED25519
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/edwards25519.h>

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
#include "../ed25519.c"

static const uint8_t base[32] = {
	0x58, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66,
	0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66,
};

int main(void) {
	mp_crypto_ed25519_ws *ws;
	mp_crypto_lock_t key;
	uint8_t s[32], out[32];

	memset(s, 0, sizeof(s));
	s[0] = 1;
	key = mp_crypto_ed25519_ws_take(&ws);
	mp_crypto_ed25519_ready(ws);
	mp_crypto_ed25519_scalarmult(ws, &ws->acc, s, &ws->base);
	mp_crypto_ed25519_encode(ws, out, &ws->acc);
	mp_crypto_ed25519_wipe(ws);
	mp_crypto_ed25519_ws_give(ws, key);
	if(memcmp(out, base, 32) != 0) {
		fprintf(stderr, "edwards25519 base mismatch\n");
		return(1);
	}
	return(0);
}
