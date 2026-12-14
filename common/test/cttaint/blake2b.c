/* cttaint-sca */
/* Keyed BLAKE2b and the unkeyed secret mode. The key and a secret message
 * stay poisoned. final() publishes the MAC. final_shares() does not. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE2
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/blake2.h>
#include "harness.h"

#include "../../crypto/hash/blake2/blake2b.c"

int main(void) {
	mp_crypto_blake2b_t ctx;
	uint8_t key[64], msg[80], tag[64];

	ct_set(key, sizeof(key), 0x42);
	ct_set(msg, sizeof(msg), 0x11);
	ct_set(tag, sizeof(tag), 0);
	ct_poison(key, sizeof(key));
	if(mp_crypto_blake2b_init_key(&ctx, key, sizeof(key), 64) != TRUE)
		return(1);
	if(mp_crypto_blake2b_update(&ctx, msg, sizeof(msg)) != TRUE)
		return(1);
	if(mp_crypto_blake2b_final(&ctx, tag) != TRUE)
		return(1);
	ct_public(tag, sizeof(tag));
	ct_use(tag, sizeof(tag));
#ifdef MP_CRYPTO_SCA
	{
		uint8_t k0[64], k1[64], sec[80];
		uint8_t d0[64], d1[64];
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
		if(mp_crypto_blake2b_init_key_shares(&ctx, k0, k1, sizeof(k0), 64) != TRUE)
			return(1);
		if(mp_crypto_blake2b_update_secret(&ctx, sec, sizeof(sec)) != TRUE)
			return(1);
		if(mp_crypto_blake2b_final_shares(&ctx, d0, d1) != TRUE)
			return(1);
		ct_use(d0, sizeof(d0));
		ct_use(d1, sizeof(d1));

		ct_set(sec, sizeof(sec), 0x21);
		ct_poison(sec, sizeof(sec));
		if(mp_crypto_blake2b_init_secret(&ctx, 64) != TRUE)
			return(1);
		if(mp_crypto_blake2b_update_secret(&ctx, sec, 40) != TRUE)
			return(1);
		if(mp_crypto_blake2b_final_shares(&ctx, d0, d1) != TRUE)
			return(1);
		ct_use(d0, sizeof(d0));
		ct_use(d1, sizeof(d1));
	}
#endif
	return(0);
}
