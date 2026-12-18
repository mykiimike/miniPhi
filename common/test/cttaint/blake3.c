/* cttaint-sca */
/* Keyed BLAKE3. The key is secret. update() takes a public message,
 * including a chunk boundary so the parent CV is exercised. With
 * MP_CRYPTO_SCA, update_secret() and final_shares() keep those bytes
 * poisoned. Derive's context string stays public. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE3
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include "../../crypto/hash/blake3/blake3.h"
#include "harness.h"

#include "../../crypto/hash/blake3/blake3.c"

int main(void) {
	mp_crypto_blake3_t ctx;
	uint8_t key[32], msg[1100], out[80];

	ct_set(key, sizeof(key), 0x42);
	ct_set(msg, sizeof(msg), 0x11);
	ct_set(out, sizeof(out), 0);
	ct_poison(key, sizeof(key));
	ct_sink_byte = (uint8_t)mp_crypto_blake3_init_key(&ctx, key, sizeof(key));
	ct_sink_byte = (uint8_t)mp_crypto_blake3_update(&ctx, msg, sizeof(msg));
	ct_sink_byte = (uint8_t)mp_crypto_blake3_final_at(&ctx, 60, out, 20);
	ct_public(out, 20);
	ct_use(out, 20);
#ifdef MP_CRYPTO_SCA
	{
		uint8_t k0[32], k1[32], sec[1100];
		uint8_t d0[64], d1[64];
		uint8_t material[64];
		const char *domain = "blake3 cttaint derive";
		unsigned int i;

		ct_set(k0, sizeof(k0), 0x42);
		ct_set(k1, sizeof(k1), 0x17);
		ct_set(sec, sizeof(sec), 0x11);
		ct_set(material, sizeof(material), 0x33);
		ct_set(d0, sizeof(d0), 0);
		ct_set(d1, sizeof(d1), 0);
		for(i = 0; i < sizeof(k0); i++)
			k0[i] ^= k1[i];
		ct_poison(k0, sizeof(k0));
		ct_poison(k1, sizeof(k1));
		ct_poison(sec, sizeof(sec));
		ct_poison(material, sizeof(material));
		ct_sink_byte = (uint8_t)mp_crypto_blake3_init_key_shares(&ctx, k0, k1, sizeof(k0));
		ct_sink_byte = (uint8_t)mp_crypto_blake3_update_secret(&ctx, sec, sizeof(sec));
		ct_sink_byte = (uint8_t)mp_crypto_blake3_final_shares(&ctx, d0, d1, 64);
		ct_use(d0, 64);
		ct_use(d1, 64);
		ct_sink_byte = (uint8_t)mp_crypto_blake3_init_secret(&ctx);
		ct_sink_byte = (uint8_t)mp_crypto_blake3_update_secret(&ctx, sec, 80);
		ct_sink_byte = (uint8_t)mp_crypto_blake3_final_shares(&ctx, d0, d1, 32);
		ct_use(d0, 32);
		ct_use(d1, 32);
		ct_sink_byte = (uint8_t)mp_crypto_blake3_init_derive(&ctx, domain, (unsigned int)strlen(domain));
		ct_sink_byte = (uint8_t)mp_crypto_blake3_update_secret(&ctx, material, sizeof(material));
		ct_sink_byte = (uint8_t)mp_crypto_blake3_final_shares(&ctx, d0, d1, 32);
		ct_use(d0, 32);
		ct_use(d1, 32);
		ct_sink_byte = (uint8_t)mp_crypto_blake3_derive(domain, (unsigned int)strlen(domain),
			material, sizeof(material), out, 33);
		ct_public(out, 33);
		ct_use(out, 33);
	}
#endif
	return(0);
}
