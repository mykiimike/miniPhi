/* cttaint-sca */
/* Keyed BLAKE2s. The key is secret. The message is public. The digest is
 * a published MAC, unpoisoned only after final. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/blake2s.h>
#include "harness.h"

#include "../../crypto/hash/blake2s/blake2s.c"

int main(void) {
	mp_crypto_blake2s_t ctx;
	uint8_t key[32], msg[80], tag[MP_CRYPTO_BLAKE2S_SIZE];

	ct_set(key, sizeof(key), 0x42);
	ct_set(msg, sizeof(msg), 0x11);
	ct_set(tag, sizeof(tag), 0);
	ct_poison(key, sizeof(key));
	ct_sink_byte = (uint8_t)mp_crypto_blake2s_init_key(&ctx, key, sizeof(key));
	ct_sink_byte = (uint8_t)mp_crypto_blake2s_update(&ctx, msg, sizeof(msg));
	ct_sink_byte = (uint8_t)mp_crypto_blake2s_final(&ctx, tag);
	ct_public(tag, sizeof(tag));
	ct_use(tag, sizeof(tag));
	return(0);
}
