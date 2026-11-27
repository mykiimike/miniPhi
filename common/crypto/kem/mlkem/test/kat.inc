/* Shared by l512.c, l768.c and l1024.c.
 * A ciphertext of the right length always decapsulates. A modified one
 * yields the implicit-rejection secret, which the malleable vectors name. */

#if MP_CRYPTO_MLKEM_LEVEL == 512
	#include "mlkem512.h"
	#define KEM_COUNT MLKEM512_COUNT
	#define kem_vec mlkem512_vec
	#define kem_at mlkem512_at
#elif MP_CRYPTO_MLKEM_LEVEL == 768
	#include "mlkem768.h"
	#define KEM_COUNT MLKEM768_COUNT
	#define kem_vec mlkem768_vec
	#define kem_at mlkem768_at
#elif MP_CRYPTO_MLKEM_LEVEL == 1024
	#include "mlkem1024.h"
	#define KEM_COUNT MLKEM1024_COUNT
	#define kem_vec mlkem1024_vec
	#define kem_at mlkem1024_at
#else
	#error MP_CRYPTO_MLKEM_LEVEL
#endif

/* H(ek) sits after s_hat and ek in both the FIPS layout and the masked one. */
#define KEM_H_AT (MP_CRYPTO_MLKEM_K * MP_CRYPTO_MLKEM_POLY12 + MP_CRYPTO_MLKEM_PUB)

int main(void) {
	unsigned int i;
	uint8_t priv[MP_CRYPTO_MLKEM_PRIV];
	uint8_t pub[MP_CRYPTO_MLKEM_PUB];
	uint8_t ss[32];
	uint8_t ss2[32];
	uint8_t ct[MP_CRYPTO_MLKEM_CT];
	int flipped = 0;
#ifdef MP_CRYPTO_SCA
	uint8_t plain[MP_CRYPTO_MLKEM_DK];
	uint8_t imported[MP_CRYPTO_MLKEM_PRIV];
	uint8_t snap[MP_CRYPTO_MLKEM_PRIV];
#endif

	for(i = 0; i < KEM_COUNT; i++) {
		int accepted = 0;
		int have = 0;
#ifdef MP_CRYPTO_SCA
		int brought = 0;
#endif

		if(kem_vec[i].n[0] != MP_CRYPTO_MLKEM_SEED) {
			if(mp_crypto_mlkem_keypair(kem_vec[i].n[0] ? kem_at(i, 0) : NULL, kem_vec[i].n[0], priv, MP_CRYPTO_MLKEM_PRIV, pub, MP_CRYPTO_MLKEM_PUB) == TRUE)
				return(host_fail("mlkem seed"));
		}
		else if(mp_crypto_mlkem_keypair(kem_at(i, 0), MP_CRYPTO_MLKEM_SEED, priv, MP_CRYPTO_MLKEM_PRIV, pub, MP_CRYPTO_MLKEM_PUB) != TRUE)
			return(host_fail("mlkem keypair"));
		else {
			have = 1;
			if(kem_vec[i].n[1] == MP_CRYPTO_MLKEM_PUB && memcmp(pub, kem_at(i, 1), MP_CRYPTO_MLKEM_PUB) != 0)
				return(host_fail("mlkem ek"));
#ifdef MP_CRYPTO_SCA
			if(mp_crypto_mlkem_priv_export(priv, MP_CRYPTO_MLKEM_PRIV, plain, sizeof(plain)) != TRUE)
				return(host_fail("mlkem export"));
			if(memcmp(plain + MP_CRYPTO_MLKEM_K * MP_CRYPTO_MLKEM_POLY12, pub, MP_CRYPTO_MLKEM_PUB) != 0)
				return(host_fail("mlkem export pub"));
			if(kem_vec[i].n[1] == MP_CRYPTO_MLKEM_PUB && memcmp(plain + MP_CRYPTO_MLKEM_K * MP_CRYPTO_MLKEM_POLY12, kem_at(i, 1), MP_CRYPTO_MLKEM_PUB) != 0)
				return(host_fail("mlkem export ek"));
			if(mp_crypto_mlkem_priv_import(plain, MP_CRYPTO_MLKEM_DK, imported, sizeof(imported)) != TRUE)
				return(host_fail("mlkem import"));
			brought = 1;
#endif
		}
		if(have && kem_vec[i].n[2] == MP_CRYPTO_MLKEM_CT && kem_vec[i].n[3] == 32) {
			if(mp_crypto_mlkem_decaps(priv, MP_CRYPTO_MLKEM_PRIV, kem_at(i, 2), MP_CRYPTO_MLKEM_CT, ss, MP_CRYPTO_MLKEM_SS) == YES && memcmp(ss, kem_at(i, 3), 32) == 0)
				accepted = 1;
#ifdef MP_CRYPTO_SCA
			if(accepted && brought) {
				if(mp_crypto_mlkem_decaps(imported, MP_CRYPTO_MLKEM_PRIV, kem_at(i, 2), MP_CRYPTO_MLKEM_CT, ss2, MP_CRYPTO_MLKEM_SS) != YES || memcmp(ss2, kem_at(i, 3), 32) != 0)
					return(host_fail("mlkem import decaps"));
			}
#endif
		}
		else if(have) {
			memset(ss, 0xa5, sizeof(ss));
			if(mp_crypto_mlkem_decaps(priv, MP_CRYPTO_MLKEM_PRIV, kem_vec[i].n[2] ? kem_at(i, 2) : ct, kem_vec[i].n[2], ss, MP_CRYPTO_MLKEM_SS) == YES)
				accepted = 1;
			else if(ss[0] != 0xa5)
				return(host_fail("mlkem short ct"));
		}
		if(kem_vec[i].result == 1 && kem_vec[i].n[0] != MP_CRYPTO_MLKEM_SEED)
			return(host_fail("mlkem valid seed"));
		if(host_expect("mlkem", kem_vec[i].result, accepted)) {
			fprintf(stderr, "id %u\n", kem_vec[i].id);
			return(1);
		}
		if(accepted && !flipped) {
			memcpy(ct, kem_at(i, 2), MP_CRYPTO_MLKEM_CT);
			ct[0] ^= 1;
			if(mp_crypto_mlkem_decaps(priv, MP_CRYPTO_MLKEM_PRIV, ct, MP_CRYPTO_MLKEM_CT, ss2, MP_CRYPTO_MLKEM_SS) != YES || memcmp(ss2, ss, 32) == 0)
				return(host_fail("mlkem flip"));
			if(mp_crypto_mlkem_decaps(priv, MP_CRYPTO_MLKEM_PRIV, ct, MP_CRYPTO_MLKEM_CT, ss, MP_CRYPTO_MLKEM_SS) != YES || memcmp(ss, ss2, 32) != 0)
				return(host_fail("mlkem flip again"));
			flipped = 1;
		}
	}
	if(!flipped)
		return(host_fail("mlkem no vector"));
	{
		uint8_t seed[64], coins[32], bad[MP_CRYPTO_MLKEM_PUB];
		unsigned int n, off;
		int b;

		for(b = 0; b < 64; b++)
			seed[b] = (uint8_t)(b + 1);
		for(b = 0; b < 32; b++)
			coins[b] = (uint8_t)(0xa0 + b);
		if(mp_crypto_mlkem_keypair(seed, 64, priv, MP_CRYPTO_MLKEM_PRIV, pub, MP_CRYPTO_MLKEM_PUB) != TRUE)
			return(host_fail("mlkem fips key"));
		if(mp_crypto_mlkem_encaps(pub, MP_CRYPTO_MLKEM_PUB, coins, 32, ss, MP_CRYPTO_MLKEM_SS, ct, MP_CRYPTO_MLKEM_CT) != MP_CRYPTO_MLKEM_CT)
			return(host_fail("mlkem fips encaps"));
		if(mp_crypto_mlkem_decaps(priv, MP_CRYPTO_MLKEM_PRIV, ct, MP_CRYPTO_MLKEM_CT, ss2, MP_CRYPTO_MLKEM_SS) != YES || memcmp(ss2, ss, 32) != 0)
			return(host_fail("mlkem fips round"));
		{
			uint8_t ss_r[32], ct_r[MP_CRYPTO_MLKEM_CT];
			uint8_t ss_m[32], ct_m[MP_CRYPTO_MLKEM_CT];
			unsigned int bi;

			memset(ss_r, 0xa5, sizeof(ss_r));
			memset(ct_r, 0xa5, sizeof(ct_r));
			test_mlkem_rng_fail = 1;
			if(mp_crypto_mlkem_encaps_rng(pub, MP_CRYPTO_MLKEM_PUB, ss_r, 32, ct_r, sizeof(ct_r)) != 0)
				return(host_fail("mlkem encaps_rng fail"));
			test_mlkem_rng_fail = 0;
			for(bi = 0; bi < 32; bi++)
				if(ss_r[bi] != 0xa5)
					return(host_fail("mlkem encaps_rng fail ss"));
			for(bi = 0; bi < sizeof(ct_r); bi++)
				if(ct_r[bi] != 0xa5)
					return(host_fail("mlkem encaps_rng fail ct"));
			if(mp_crypto_mlkem_encaps_rng(pub, MP_CRYPTO_MLKEM_PUB, ss_r, 31, ct_r, sizeof(ct_r)) != 0)
				return(host_fail("mlkem encaps_rng size"));
			if(ss_r[0] != 0xa5 || ct_r[0] != 0xa5)
				return(host_fail("mlkem encaps_rng size wrote"));
			if(mp_crypto_mlkem_encaps_rng(pub, MP_CRYPTO_MLKEM_PUB, ss_r, 32, ct_r, sizeof(ct_r)) != MP_CRYPTO_MLKEM_CT)
				return(host_fail("mlkem encaps_rng"));
			if(mp_crypto_mlkem_decaps(priv, MP_CRYPTO_MLKEM_PRIV, ct_r, sizeof(ct_r), ss2, 32) != YES || memcmp(ss2, ss_r, 32) != 0)
				return(host_fail("mlkem encaps_rng round"));
			if(mp_crypto_mlkem_encaps(pub, MP_CRYPTO_MLKEM_PUB, test_mlkem_rng_out, 32, ss_m, 32, ct_m, sizeof(ct_m)) != MP_CRYPTO_MLKEM_CT)
				return(host_fail("mlkem encaps_rng replay"));
#if defined(MP_CRYPTO_SCA) && MP_CRYPTO_SCA_ENCAPS
			if(memcmp(ct_r, ct_m, sizeof(ct_r)) == 0 && memcmp(ss_r, ss_m, 32) == 0)
				return(host_fail("mlkem encaps_rng share"));
#else
			if(memcmp(ct_r, ct_m, sizeof(ct_r)) != 0 || memcmp(ss_r, ss_m, 32) != 0)
				return(host_fail("mlkem encaps_rng coins"));
#endif
		}
		{
			uint8_t alt[MP_CRYPTO_MLKEM_PRIV];
			uint8_t snap[MP_CRYPTO_MLKEM_PRIV];

			memcpy(snap, priv, sizeof(snap));
			memset(ss2, 0xa5, 32);
			if(mp_crypto_mlkem_decaps_to(priv, sizeof(priv), alt, sizeof(alt) - 1, ct, MP_CRYPTO_MLKEM_CT, ss2, 32) != NO || ss2[0] != 0xa5)
				return(host_fail("mlkem decaps_to size"));
			if(mp_crypto_mlkem_decaps_to(priv, sizeof(priv), alt, sizeof(alt), ct, MP_CRYPTO_MLKEM_CT, ss2, 32) != YES || memcmp(ss2, ss, 32) != 0)
				return(host_fail("mlkem decaps_to"));
			if(memcmp(priv, snap, sizeof(snap)) != 0)
				return(host_fail("mlkem decaps_to in"));
#ifdef MP_CRYPTO_SCA
			if(memcmp(alt + MP_CRYPTO_MLKEM_K * MP_CRYPTO_MLKEM_POLY12, snap + MP_CRYPTO_MLKEM_K * MP_CRYPTO_MLKEM_POLY12, MP_CRYPTO_MLKEM_PUB + 32) != 0)
				return(host_fail("mlkem decaps_to ek"));
			if(memcmp(alt, snap, MP_CRYPTO_MLKEM_K * MP_CRYPTO_MLKEM_POLY12) == 0)
				return(host_fail("mlkem decaps_to share"));
#else
			if(memcmp(alt, snap, sizeof(alt)) != 0)
				return(host_fail("mlkem decaps_to copy"));
#endif
			if(mp_crypto_mlkem_decaps_to(alt, sizeof(alt), alt, sizeof(alt), ct, MP_CRYPTO_MLKEM_CT, ss2, 32) != YES || memcmp(ss2, ss, 32) != 0)
				return(host_fail("mlkem decaps_to same"));
		}
		/* 12-bit coefficient: low 8 in byte 0, high 4 in the low nibble of byte 1. 3328 is q - 1. */
		memcpy(bad, pub, sizeof(bad));
		bad[0] = 0x00;
		bad[1] = (uint8_t)((bad[1] & 0xf0) | 0x0d);
		if(mp_crypto_mlkem_encaps(bad, MP_CRYPTO_MLKEM_PUB, coins, 32, ss, MP_CRYPTO_MLKEM_SS, ct, MP_CRYPTO_MLKEM_CT) != MP_CRYPTO_MLKEM_CT)
			return(host_fail("mlkem q-1"));
		memcpy(bad, pub, sizeof(bad));
		bad[0] = 0x01;
		bad[1] = (uint8_t)((bad[1] & 0xf0) | 0x0d);
		memset(ss, 0xa5, 32);
		memset(ct, 0xa5, sizeof(ct));
		if(mp_crypto_mlkem_encaps(bad, MP_CRYPTO_MLKEM_PUB, coins, 32, ss, MP_CRYPTO_MLKEM_SS, ct, MP_CRYPTO_MLKEM_CT) != 0)
			return(host_fail("mlkem modulus"));
		if(mp_crypto_mlkem_encaps_rng(bad, MP_CRYPTO_MLKEM_PUB, ss, MP_CRYPTO_MLKEM_SS, ct, MP_CRYPTO_MLKEM_CT) != 0)
			return(host_fail("mlkem encaps_rng modulus"));
		for(n = 0; n < 32; n++)
			if(ss[n] != 0xa5)
				return(host_fail("mlkem modulus ss"));
		for(n = 0; n < sizeof(ct); n++)
			if(ct[n] != 0xa5)
				return(host_fail("mlkem modulus ct"));
		memcpy(bad, pub, sizeof(bad));
		off = (MP_CRYPTO_MLKEM_K - 1) * MP_CRYPTO_MLKEM_POLY12;
		bad[off] = 0xff;
		bad[off + 1] = (uint8_t)((bad[off + 1] & 0xf0) | 0x0f);
		if(mp_crypto_mlkem_encaps(bad, MP_CRYPTO_MLKEM_PUB, coins, 32, ss, MP_CRYPTO_MLKEM_SS, ct, MP_CRYPTO_MLKEM_CT) != 0)
			return(host_fail("mlkem modulus high"));
		for(n = 0; n < 32; n++)
			if(ss[n] != 0xa5)
				return(host_fail("mlkem modulus high ss"));
		for(n = 0; n < sizeof(ct); n++)
			if(ct[n] != 0xa5)
				return(host_fail("mlkem modulus high ct"));
		if(mp_crypto_mlkem_encaps(pub, MP_CRYPTO_MLKEM_PUB, coins, 32, ss, MP_CRYPTO_MLKEM_SS, ct, MP_CRYPTO_MLKEM_CT) != MP_CRYPTO_MLKEM_CT)
			return(host_fail("mlkem encaps after"));
		priv[KEM_H_AT] ^= 0x01;
		memset(ss2, 0x3c, 32);
		if(mp_crypto_mlkem_decaps(priv, MP_CRYPTO_MLKEM_PRIV, ct, MP_CRYPTO_MLKEM_CT, ss2, MP_CRYPTO_MLKEM_SS) != NO)
			return(host_fail("mlkem hash"));
		if(ss2[0] != 0x3c)
			return(host_fail("mlkem hash ss"));
		priv[KEM_H_AT] ^= 0x01;
		if(mp_crypto_mlkem_decaps(priv, MP_CRYPTO_MLKEM_PRIV, ct, MP_CRYPTO_MLKEM_CT, ss2, MP_CRYPTO_MLKEM_SS) != YES || memcmp(ss2, ss, 32) != 0)
			return(host_fail("mlkem hash ok"));
#ifdef MP_CRYPTO_SCA
		{
			unsigned int sbytes = MP_CRYPTO_MLKEM_K * MP_CRYPTO_MLKEM_POLY12;
			unsigned int z_at = KEM_H_AT + 32;
			unsigned int s1_at = z_at + 32;
			unsigned int z1_at = s1_at + sbytes;

			if(mp_crypto_mlkem_priv_export(priv, MP_CRYPTO_MLKEM_PRIV, plain, sizeof(plain)) != TRUE)
				return(host_fail("mlkem export round"));
			memcpy(snap, priv, sizeof(snap));
			if(mp_crypto_mlkem_decaps(priv, MP_CRYPTO_MLKEM_PRIV, ct, MP_CRYPTO_MLKEM_CT, ss2, MP_CRYPTO_MLKEM_SS) != YES || memcmp(ss2, ss, 32) != 0)
				return(host_fail("mlkem refresh ss"));
			if(memcmp(snap, priv, sizeof(snap)) == 0)
				return(host_fail("mlkem shares same"));
			if(memcmp(snap + sbytes, priv + sbytes, MP_CRYPTO_MLKEM_PUB + 32) != 0)
				return(host_fail("mlkem ek moved"));
			if(memcmp(snap, priv, sbytes) == 0 || memcmp(snap + z_at, priv + z_at, 32) == 0)
				return(host_fail("mlkem share0 same"));
			if(memcmp(snap + s1_at, priv + s1_at, sbytes) == 0 || memcmp(snap + z1_at, priv + z1_at, 32) == 0)
				return(host_fail("mlkem share1 same"));
			if(mp_crypto_mlkem_priv_export(priv, MP_CRYPTO_MLKEM_PRIV, imported, MP_CRYPTO_MLKEM_DK) != TRUE)
				return(host_fail("mlkem export again"));
			if(memcmp(plain, imported, MP_CRYPTO_MLKEM_DK) != 0)
				return(host_fail("mlkem export stable"));
			memcpy(snap, priv, sizeof(snap));
			memset(ss2, 0x5a, 32);
			test_mask_entropy_fail = 1;
			if(mp_crypto_mlkem_decaps(priv, MP_CRYPTO_MLKEM_PRIV, ct, MP_CRYPTO_MLKEM_CT, ss2, MP_CRYPTO_MLKEM_SS) != NO)
				return(host_fail("mlkem entropy"));
			test_mask_entropy_fail = 0;
			if(ss2[0] != 0x5a)
				return(host_fail("mlkem entropy ss"));
			if(memcmp(snap, priv, sizeof(snap)) != 0)
				return(host_fail("mlkem entropy key"));
			if(mp_crypto_mlkem_decaps(priv, MP_CRYPTO_MLKEM_PRIV, ct, MP_CRYPTO_MLKEM_CT, ss2, MP_CRYPTO_MLKEM_SS) != YES || memcmp(ss2, ss, 32) != 0)
				return(host_fail("mlkem entropy after"));
		}
#endif
	}
	host_report("mlkem");
	return(0);
}
