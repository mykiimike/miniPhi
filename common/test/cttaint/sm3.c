/* cttaint-sca */
/* Public SM3 takes a secret-looking message and publishes the digest.
 * Under MP_CRYPTO_SCA the secret and shares paths keep the message poisoned.
 * final() publishes the digest. final_shares() and mp_crypto_sm3_mask_final()
 * leave both shares poisoned. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SM3
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include "../../crypto/hash/sm3/sm3.h"
#include "harness.h"

#include "../../crypto/hash/sm3/sm3.c"

int main(void) {
	mp_crypto_sm3_t ctx;
	uint8_t msg[80], dig[MP_CRYPTO_SM3_SIZE];

	ct_set(msg, sizeof(msg), 0x11);
	ct_set(dig, sizeof(dig), 0);
	ct_poison(msg, sizeof(msg));
	ct_sink_byte = (uint8_t)mp_crypto_sm3(msg, sizeof(msg), dig);
	ct_public(dig, sizeof(dig));
	ct_use(dig, sizeof(dig));
	ct_set(dig, sizeof(dig), 0);
	ct_sink_byte = (uint8_t)mp_crypto_sm3_init(&ctx);
	ct_sink_byte = (uint8_t)mp_crypto_sm3_update(&ctx, msg, 40);
	ct_sink_byte = (uint8_t)mp_crypto_sm3_update(&ctx, msg + 40, sizeof(msg) - 40);
	ct_sink_byte = (uint8_t)mp_crypto_sm3_final(&ctx, dig);
	ct_public(dig, sizeof(dig));
	ct_use(dig, sizeof(dig));
#ifdef MP_CRYPTO_SCA
	{
		uint8_t m0[80], m1[80];
		uint8_t d0[32], d1[32];
		unsigned int i;
		mp_crypto_mask_rng_t rng;
		mp_crypto_sm3_mask_t mask;

		ct_set(m0, sizeof(m0), 0x11);
		ct_set(m1, sizeof(m1), 0x22);
		ct_set(d0, sizeof(d0), 0);
		ct_set(d1, sizeof(d1), 0);
		for(i = 0; i < sizeof(m0); i++)
			m0[i] ^= m1[i];
		ct_poison(msg, sizeof(msg));
		ct_poison(m0, sizeof(m0));
		ct_poison(m1, sizeof(m1));
		ct_sink_byte = (uint8_t)mp_crypto_sm3_init_secret(&ctx);
		ct_sink_byte = (uint8_t)mp_crypto_sm3_update_secret(&ctx, msg, sizeof(msg));
		ct_sink_byte = (uint8_t)mp_crypto_sm3_final(&ctx, dig);
		ct_public(dig, sizeof(dig));
		ct_use(dig, sizeof(dig));
		ct_sink_byte = (uint8_t)mp_crypto_sm3_init_secret(&ctx);
		ct_sink_byte = (uint8_t)mp_crypto_sm3_update_shares(&ctx, m0, m1, sizeof(m0));
		ct_sink_byte = (uint8_t)mp_crypto_sm3_final_shares(&ctx, d0, d1);
		ct_use(d0, sizeof(d0));
		ct_use(d1, sizeof(d1));
		ct_sink_byte = (uint8_t)mp_crypto_mask_start(&rng);
		ct_sink_byte = (uint8_t)mp_crypto_sm3_mask_init(&mask);
		ct_sink_byte = (uint8_t)mp_crypto_sm3_mask_refresh(&mask, &rng);
		ct_sink_byte = (uint8_t)mp_crypto_sm3_mask_update(&mask, &rng, m0, m1, sizeof(m0));
		ct_sink_byte = (uint8_t)mp_crypto_sm3_mask_final(&mask, &rng, d0, d1);
		mp_crypto_mask_stop(&rng);
		ct_use(d0, sizeof(d0));
		ct_use(d1, sizeof(d1));
	}
#endif
	return(0);
}
