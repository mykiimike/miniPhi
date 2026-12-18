/* cttaint-sca */
/* AES-CMAC. The key is secret. The message is public.
 * The tag is a published MAC, unpoisoned only after the call. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER_AES
#define MP_CRYPTO_AES_BITS 128
#define SUPPORT_COMMON_CRYPTO_MAC_CMAC
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/aes.h>
#include <crypto/cmac.h>
#include "harness.h"

#include "../../crypto/cipher/aes/aes.c"
#include "../../crypto/mac/cmac/cmac.c"

static void mac(unsigned int keylen, unsigned int n) {
	uint8_t key[32], msg[40], tag[16];

	ct_set(key, sizeof(key), 0x42);
	ct_set(msg, sizeof(msg), 0x11);
	ct_set(tag, sizeof(tag), 0);
	ct_poison(key, keylen);
	ct_sink_byte = (uint8_t)mp_crypto_cmac(key, keylen, n ? msg : NULL, n, tag);
	ct_public(tag, sizeof(tag));
	ct_use(tag, sizeof(tag));
}

int main(void) {
	mac(16, 0);
	mac(16, 16);
	mac(16, 40);
	mac(24, 16);
	mac(32, 40);
	return(0);
}
