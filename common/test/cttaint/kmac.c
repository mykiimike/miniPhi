/* cttaint-sca */
/* KMAC. The key is secret. The message and S are public.
 * The tag is a published MAC, unpoisoned only after the call.
 * final_shares() leaves both shares poisoned.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_MAC_KMAC
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/kmac.h>
#include "harness.h"

#include "../../crypto/hash/shake/shake.c"
#include "../../crypto/mac/kmac/kmac.c"

int main(void) {
	uint8_t key[32], msg[40], S[8], tag[32];

	ct_set(key, sizeof(key), 0x42);
	ct_set(msg, sizeof(msg), 0x11);
	ct_set(S, sizeof(S), 0x21);
	ct_set(tag, sizeof(tag), 0);
	ct_poison(key, sizeof(key));
	ct_sink_byte = (uint8_t)mp_crypto_kmac128(key, sizeof(key), msg, sizeof(msg), S, sizeof(S), tag, sizeof(tag));
	ct_public(tag, sizeof(tag));
	ct_use(tag, sizeof(tag));
	ct_sink_byte = (uint8_t)mp_crypto_kmac256(key, sizeof(key), NULL, 0, NULL, 0, tag, 32);
	ct_public(tag, 32);
	ct_use(tag, 32);
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_kmac_t ctx;
		uint8_t d0[32], d1[32];

		ct_set(d0, sizeof(d0), 0);
		ct_set(d1, sizeof(d1), 0);
		if(mp_crypto_kmac128_init(&ctx, key, sizeof(key), S, sizeof(S)) != TRUE)
			return(1);
		mp_crypto_kmac_update(&ctx, msg, sizeof(msg));
		if(mp_crypto_kmac_final_shares(&ctx, d0, d1, 32) != 32u)
			return(1);
		ct_use(d0, sizeof(d0));
		ct_use(d1, sizeof(d1));
	}
#endif
	return(0);
}
