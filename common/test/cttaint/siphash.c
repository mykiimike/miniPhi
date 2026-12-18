/* cttaint-sca */
/* SipHash-2-4. The key stays poisoned. final() publishes the tag.
 * final_shares() does not: both shares stay poisoned and are only used.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_MAC_SIPHASH
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include "harness.h"

#include "../../crypto/mac/siphash/siphash.c"

int main(void) {
	mp_crypto_siphash_t ctx;
	uint8_t key[16], msg[24], tag[8];

	ct_set(key, sizeof(key), 0x3c);
	ct_set(msg, sizeof(msg), 0x11);
	ct_set(tag, sizeof(tag), 0);
	ct_poison(key, sizeof(key));
	if(mp_crypto_siphash_init(&ctx, key, sizeof(key)) != TRUE)
		return(1);
	if(mp_crypto_siphash_update(&ctx, msg, sizeof(msg)) != TRUE)
		return(1);
	if(mp_crypto_siphash_final(&ctx, tag) != TRUE)
		return(1);
	ct_public(tag, sizeof(tag));
	ct_use(tag, sizeof(tag));
#ifdef MP_CRYPTO_SCA
	{
		uint8_t k0[16], k1[16], sec[24];
		uint8_t d0[8], d1[8];
		unsigned int i;

		ct_set(k0, sizeof(k0), 0x3c);
		ct_set(k1, sizeof(k1), 0x17);
		ct_set(sec, sizeof(sec), 0x21);
		ct_set(d0, sizeof(d0), 0);
		ct_set(d1, sizeof(d1), 0);
		for(i = 0; i < sizeof(k0); i++)
			k0[i] ^= k1[i];
		ct_poison(k0, sizeof(k0));
		ct_poison(k1, sizeof(k1));
		ct_poison(sec, sizeof(sec));
		if(mp_crypto_siphash_init_shares(&ctx, k0, k1, sizeof(k0)) != TRUE)
			return(1);
		if(mp_crypto_siphash_update_secret(&ctx, sec, sizeof(sec)) != TRUE)
			return(1);
		if(mp_crypto_siphash_final_shares(&ctx, d0, d1) != TRUE)
			return(1);
		ct_use(d0, sizeof(d0));
		ct_use(d1, sizeof(d1));
	}
#endif
	return(0);
}
