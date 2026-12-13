/* Shared by the HQC-1, HQC-3 and HQC-5 host tests.
 * The header stores the keygen seed, the encaps coins, SHAKE256 of pk, sk
 * and ct, and the full shared secret. */

#if MP_CRYPTO_HQC_LEVEL == 1
	#include "hqc1.h"
	#define KEM_COUNT HQC1_COUNT
	#define kem_vec hqc1_vec
	#define kem_at hqc1_at
#elif MP_CRYPTO_HQC_LEVEL == 3
	#include "hqc3.h"
	#define KEM_COUNT HQC3_COUNT
	#define kem_vec hqc3_vec
	#define kem_at hqc3_at
#elif MP_CRYPTO_HQC_LEVEL == 5
	#include "hqc5.h"
	#define KEM_COUNT HQC5_COUNT
	#define kem_vec hqc5_vec
	#define kem_at hqc5_at
#else
	#error MP_CRYPTO_HQC_LEVEL must be 1, 3 or 5
#endif

static void dig32(uint8_t dig[32], const void *p, unsigned n) {
	mp_crypto_shake256(dig, 32, p, n);
}

int main(void) {
	unsigned int i;
	uint8_t priv[MP_CRYPTO_HQC_PRIV];
	uint8_t pub[MP_CRYPTO_HQC_PUB];
	uint8_t ct[MP_CRYPTO_HQC_CT];
	uint8_t ss[MP_CRYPTO_HQC_SS];
	uint8_t ss2[MP_CRYPTO_HQC_SS];
	uint8_t dig[32];

	if(!KEM_COUNT)
		return(host_fail("hqc no vector"));
	for(i = 0; i < KEM_COUNT; i++) {
		if(kem_vec[i].n[0] != MP_CRYPTO_HQC_SEED || kem_vec[i].n[1] != MP_CRYPTO_HQC_COINS)
			return(host_fail("hqc lengths"));
		if(mp_crypto_hqc_keypair(kem_at(i, 0), MP_CRYPTO_HQC_SEED, priv, MP_CRYPTO_HQC_PRIV, pub, MP_CRYPTO_HQC_PUB) != TRUE)
			return(host_fail("hqc keypair"));
		dig32(dig, pub, MP_CRYPTO_HQC_PUB);
		if(memcmp(dig, kem_at(i, 2), 32) != 0)
			return(host_fail("hqc pk"));
#ifdef MP_CRYPTO_SCA
		{
			uint8_t plain[MP_CRYPTO_HQC_PRIV_PLAIN];

			if(mp_crypto_hqc_priv_export(priv, MP_CRYPTO_HQC_PRIV, plain, sizeof(plain)) != TRUE)
				return(host_fail("hqc export"));
			dig32(dig, plain, sizeof(plain));
		}
#else
		dig32(dig, priv, MP_CRYPTO_HQC_PRIV);
#endif
		if(memcmp(dig, kem_at(i, 3), 32) != 0)
			return(host_fail("hqc sk"));
		if(mp_crypto_hqc_encaps(pub, MP_CRYPTO_HQC_PUB, kem_at(i, 1), MP_CRYPTO_HQC_COINS, ss, MP_CRYPTO_HQC_SS, ct, MP_CRYPTO_HQC_CT) != MP_CRYPTO_HQC_CT)
			return(host_fail("hqc encaps"));
		dig32(dig, ct, MP_CRYPTO_HQC_CT);
		if(memcmp(dig, kem_at(i, 4), 32) != 0)
			return(host_fail("hqc ct"));
		if(kem_vec[i].n[5] != MP_CRYPTO_HQC_SS || memcmp(ss, kem_at(i, 5), MP_CRYPTO_HQC_SS) != 0)
			return(host_fail("hqc ss"));
		if(mp_crypto_hqc_decaps(priv, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT, ss2, MP_CRYPTO_HQC_SS) != YES || memcmp(ss2, ss, MP_CRYPTO_HQC_SS) != 0)
			return(host_fail("hqc decaps"));
		host_valid_n++;
	}
	host_report("hqc");
	return(0);
}
