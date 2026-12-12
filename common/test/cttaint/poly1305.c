/* Poly1305. The 32-byte one-time key is secret. The message is public.
 * The tag is published, so it is unpoisoned only after final. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_MAC_POLY1305
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/poly1305.h>
#include "harness.h"

#include "../../crypto/mac/poly1305/poly1305.c"

int main(void) {
	mp_crypto_poly1305_t ctx;
	uint8_t key[32], msg[64], tag[16];

	ct_set(key, sizeof(key), 0x17);
	ct_set(msg, sizeof(msg), 0x28);
	ct_set(tag, sizeof(tag), 0);
	ct_poison(key, sizeof(key));
	ct_sink_byte = (uint8_t)mp_crypto_poly1305_init(&ctx, key, sizeof(key));
	mp_crypto_poly1305_update(&ctx, msg, sizeof(msg));
	mp_crypto_poly1305_final(&ctx, tag);
	ct_public(tag, sizeof(tag));
	ct_use(tag, sizeof(tag));
	mp_crypto_poly1305_free(&ctx);
	return(0);
}
