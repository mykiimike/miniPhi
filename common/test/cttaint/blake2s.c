/* cttaint-sca */
/* Keyed BLAKE2s. The key is secret. update() takes a public message.
 * With MP_CRYPTO_SCA, update_secret() takes a secret message and
 * final_shares() leaves the digest shared, so those bytes stay poisoned. */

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
#ifdef MP_CRYPTO_SCA
	{
		uint8_t k0[32], k1[32], sec[80];
		uint8_t d0[32], d1[32];
		unsigned int i;

		ct_set(k0, sizeof(k0), 0x42);
		ct_set(k1, sizeof(k1), 0x17);
		ct_set(sec, sizeof(sec), 0x11);
		ct_set(d0, sizeof(d0), 0);
		ct_set(d1, sizeof(d1), 0);
		for(i = 0; i < sizeof(k0); i++)
			k0[i] ^= k1[i];
		ct_poison(k0, sizeof(k0));
		ct_poison(k1, sizeof(k1));
		ct_poison(sec, sizeof(sec));
		ct_sink_byte = (uint8_t)mp_crypto_blake2s_init_key_shares(&ctx, k0, k1, sizeof(k0));
		ct_sink_byte = (uint8_t)mp_crypto_blake2s_update_secret(&ctx, sec, sizeof(sec));
		ct_sink_byte = (uint8_t)mp_crypto_blake2s_final_shares(&ctx, d0, d1);
		ct_use(d0, sizeof(d0));
		ct_use(d1, sizeof(d1));
	}
#endif
	return(0);
}
