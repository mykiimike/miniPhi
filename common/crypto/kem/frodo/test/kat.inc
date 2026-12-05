/* Shared by the twelve FrodoKEM host tests.
 * The header stores the keygen seed, the encaps coins, SHAKE256 of pk, sk
 * and ct, and the full shared secret. A ciphertext with one bit flipped in
 * B', in C or in the salt still decapsulates, to SHAKE(ct || s). A secret
 * key whose stored SHAKE(pk) or embedded pk was altered is refused. */

#if MP_CRYPTO_FRODO_LEVEL == 640 && _MP_FRODO_PRG == _MP_FRODO_PRG_SHAKE && _MP_FRODO_VAR == _MP_FRODO_VAR_FRODO
	#include "f640shake.h"
	#define KEM_COUNT F640SHAKE_COUNT
	#define kem_vec f640shake_vec
	#define kem_at f640shake_at
#elif MP_CRYPTO_FRODO_LEVEL == 640 && _MP_FRODO_PRG == _MP_FRODO_PRG_AES && _MP_FRODO_VAR == _MP_FRODO_VAR_FRODO
	#include "f640aes.h"
	#define KEM_COUNT F640AES_COUNT
	#define kem_vec f640aes_vec
	#define kem_at f640aes_at
#elif MP_CRYPTO_FRODO_LEVEL == 976 && _MP_FRODO_PRG == _MP_FRODO_PRG_SHAKE && _MP_FRODO_VAR == _MP_FRODO_VAR_FRODO
	#include "f976shake.h"
	#define KEM_COUNT F976SHAKE_COUNT
	#define kem_vec f976shake_vec
	#define kem_at f976shake_at
#elif MP_CRYPTO_FRODO_LEVEL == 976 && _MP_FRODO_PRG == _MP_FRODO_PRG_AES && _MP_FRODO_VAR == _MP_FRODO_VAR_FRODO
	#include "f976aes.h"
	#define KEM_COUNT F976AES_COUNT
	#define kem_vec f976aes_vec
	#define kem_at f976aes_at
#elif MP_CRYPTO_FRODO_LEVEL == 1344 && _MP_FRODO_PRG == _MP_FRODO_PRG_SHAKE && _MP_FRODO_VAR == _MP_FRODO_VAR_FRODO
	#include "f1344shake.h"
	#define KEM_COUNT F1344SHAKE_COUNT
	#define kem_vec f1344shake_vec
	#define kem_at f1344shake_at
#elif MP_CRYPTO_FRODO_LEVEL == 1344 && _MP_FRODO_PRG == _MP_FRODO_PRG_AES && _MP_FRODO_VAR == _MP_FRODO_VAR_FRODO
	#include "f1344aes.h"
	#define KEM_COUNT F1344AES_COUNT
	#define kem_vec f1344aes_vec
	#define kem_at f1344aes_at
#elif MP_CRYPTO_FRODO_LEVEL == 640 && _MP_FRODO_PRG == _MP_FRODO_PRG_SHAKE && _MP_FRODO_VAR == _MP_FRODO_VAR_EFRODO
	#include "e640shake.h"
	#define KEM_COUNT E640SHAKE_COUNT
	#define kem_vec e640shake_vec
	#define kem_at e640shake_at
#elif MP_CRYPTO_FRODO_LEVEL == 640 && _MP_FRODO_PRG == _MP_FRODO_PRG_AES && _MP_FRODO_VAR == _MP_FRODO_VAR_EFRODO
	#include "e640aes.h"
	#define KEM_COUNT E640AES_COUNT
	#define kem_vec e640aes_vec
	#define kem_at e640aes_at
#elif MP_CRYPTO_FRODO_LEVEL == 976 && _MP_FRODO_PRG == _MP_FRODO_PRG_SHAKE && _MP_FRODO_VAR == _MP_FRODO_VAR_EFRODO
	#include "e976shake.h"
	#define KEM_COUNT E976SHAKE_COUNT
	#define kem_vec e976shake_vec
	#define kem_at e976shake_at
#elif MP_CRYPTO_FRODO_LEVEL == 976 && _MP_FRODO_PRG == _MP_FRODO_PRG_AES && _MP_FRODO_VAR == _MP_FRODO_VAR_EFRODO
	#include "e976aes.h"
	#define KEM_COUNT E976AES_COUNT
	#define kem_vec e976aes_vec
	#define kem_at e976aes_at
#elif MP_CRYPTO_FRODO_LEVEL == 1344 && _MP_FRODO_PRG == _MP_FRODO_PRG_SHAKE && _MP_FRODO_VAR == _MP_FRODO_VAR_EFRODO
	#include "e1344shake.h"
	#define KEM_COUNT E1344SHAKE_COUNT
	#define kem_vec e1344shake_vec
	#define kem_at e1344shake_at
#elif MP_CRYPTO_FRODO_LEVEL == 1344 && _MP_FRODO_PRG == _MP_FRODO_PRG_AES && _MP_FRODO_VAR == _MP_FRODO_VAR_EFRODO
	#include "e1344aes.h"
	#define KEM_COUNT E1344AES_COUNT
	#define kem_vec e1344aes_vec
	#define kem_at e1344aes_at
#else
	#error FrodoKEM test combination
#endif

static void dig32(uint8_t dig[32], const void *p, unsigned n) {
	mp_crypto_shake256(dig, 32, p, n);
}

static int frodo_rng_fail;

mp_ret_t mp_crypto_rng_bytes(void *out, unsigned int size) {
	uint8_t *p = out;
	unsigned int i;
	static uint32_t x = 0xC0FFEEu;

	if(frodo_rng_fail || !out || !size)
		return(FALSE);
	for(i = 0; i < size; i++) {
		x = x * 1664525u + 1013904223u;
		p[i] = (uint8_t)(x >> 16);
	}
	return(TRUE);
}

/* last byte of the stored SHAKE(pk); the masked key continues after it */
#define FRODO_PKH_LAST (MP_CRYPTO_FRODO_SS + MP_CRYPTO_FRODO_PUB + 2u * MP_CRYPTO_FRODO_N * MP_CRYPTO_FRODO_NBAR + MP_CRYPTO_FRODO_SS - 1u)

int main(void) {
	unsigned int i;
	uint8_t priv[MP_CRYPTO_FRODO_PRIV];
	uint8_t pub[MP_CRYPTO_FRODO_PUB];
	uint8_t ct[MP_CRYPTO_FRODO_CT];
	uint8_t ss[MP_CRYPTO_FRODO_SS];
	uint8_t ss2[MP_CRYPTO_FRODO_SS];
	uint8_t rej[MP_CRYPTO_FRODO_SS];
	uint8_t dig[32];
	static uint8_t slot[MP_CRYPTO_FRODO_PRIV];
#ifdef MP_CRYPTO_SCA
	static uint8_t std[MP_CRYPTO_FRODO_PRIV_STD];
	static uint8_t back[MP_CRYPTO_FRODO_PRIV_STD];
	static uint8_t snap[MP_CRYPTO_FRODO_PRIV];
#endif
	/* one byte of B', of C and of the salt, plus one so 0 means none */
	static const unsigned flip[3] = { 1, MP_CRYPTO_FRODO_C1 + 1, MP_CRYPTO_FRODO_SALT ? MP_CRYPTO_FRODO_C1 + MP_CRYPTO_FRODO_C2 + 1 : 0 };
	unsigned r;
	int flipped = 0;

	if(!KEM_COUNT)
		return(host_fail("frodo no vector"));
	for(i = 0; i < KEM_COUNT; i++) {
		if(kem_vec[i].n[0] != MP_CRYPTO_FRODO_SEED || kem_vec[i].n[1] != MP_CRYPTO_FRODO_COINS)
			return(host_fail("frodo lengths"));
		if(mp_crypto_frodo_keypair(kem_at(i, 0), MP_CRYPTO_FRODO_SEED, priv, MP_CRYPTO_FRODO_PRIV, pub, MP_CRYPTO_FRODO_PUB) != TRUE)
			return(host_fail("frodo keypair"));
		dig32(dig, pub, MP_CRYPTO_FRODO_PUB);
		if(memcmp(dig, kem_at(i, 2), 32) != 0)
			return(host_fail("frodo pk"));
#ifdef MP_CRYPTO_SCA
		if(mp_crypto_frodo_priv_export(priv, MP_CRYPTO_FRODO_PRIV, std, sizeof(std)) != TRUE)
			return(host_fail("frodo export"));
		dig32(dig, std, MP_CRYPTO_FRODO_PRIV_STD);
#else
		dig32(dig, priv, MP_CRYPTO_FRODO_PRIV);
#endif
		if(memcmp(dig, kem_at(i, 3), 32) != 0)
			return(host_fail("frodo sk"));
		if(mp_crypto_frodo_encaps(pub, MP_CRYPTO_FRODO_PUB, kem_at(i, 1), MP_CRYPTO_FRODO_COINS, ss, MP_CRYPTO_FRODO_SS, ct, MP_CRYPTO_FRODO_CT) != MP_CRYPTO_FRODO_CT)
			return(host_fail("frodo encaps"));
		dig32(dig, ct, MP_CRYPTO_FRODO_CT);
		if(memcmp(dig, kem_at(i, 4), 32) != 0)
			return(host_fail("frodo ct"));
		if(kem_vec[i].n[5] != MP_CRYPTO_FRODO_SS || memcmp(ss, kem_at(i, 5), MP_CRYPTO_FRODO_SS) != 0)
			return(host_fail("frodo ss"));
#ifdef MP_CRYPTO_SCA
		if(mp_crypto_frodo_priv_import(std, MP_CRYPTO_FRODO_PRIV_STD, priv, sizeof(priv)) != TRUE)
			return(host_fail("frodo import"));
		memcpy(snap, priv, sizeof(priv));
#endif
		if(mp_crypto_frodo_decaps(priv, MP_CRYPTO_FRODO_PRIV, ct, MP_CRYPTO_FRODO_CT, ss2, MP_CRYPTO_FRODO_SS) != YES || memcmp(ss2, ss, MP_CRYPTO_FRODO_SS) != 0)
			return(host_fail("frodo decaps"));
#ifdef MP_CRYPTO_SCA
		if(memcmp(snap, priv, sizeof(priv)) == 0)
			return(host_fail("frodo shares"));
		if(memcmp(priv + MP_CRYPTO_FRODO_SS, snap + MP_CRYPTO_FRODO_SS, MP_CRYPTO_FRODO_PUB) != 0)
			return(host_fail("frodo pk moved"));
		if(mp_crypto_frodo_priv_export(priv, sizeof(priv), back, sizeof(back)) != TRUE || memcmp(back, std, sizeof(std)) != 0)
			return(host_fail("frodo export drifted"));
		memcpy(snap, priv, sizeof(priv));
		if(mp_crypto_frodo_decaps(priv, MP_CRYPTO_FRODO_PRIV, ct, MP_CRYPTO_FRODO_CT, ss2, MP_CRYPTO_FRODO_SS) != YES || memcmp(ss2, ss, MP_CRYPTO_FRODO_SS) != 0)
			return(host_fail("frodo decaps again"));
		if(memcmp(snap, priv, sizeof(priv)) == 0)
			return(host_fail("frodo shares again"));
#endif
		if(!flipped) {
			static uint8_t ctR[MP_CRYPTO_FRODO_CT];
			uint8_t ssR[MP_CRYPTO_FRODO_SS];
			uint8_t ssB[MP_CRYPTO_FRODO_SS];

			ssR[0] = 0xa5;
			ctR[0] = 0x5a;
			frodo_rng_fail = 1;
			if(mp_crypto_frodo_encaps_rng(pub, MP_CRYPTO_FRODO_PUB, ssR, MP_CRYPTO_FRODO_SS, ctR, MP_CRYPTO_FRODO_CT) != 0 || ssR[0] != 0xa5 || ctR[0] != 0x5a) {
				frodo_rng_fail = 0;
				return(host_fail("frodo encaps_rng fail"));
			}
			frodo_rng_fail = 0;
			if(mp_crypto_frodo_encaps_rng(pub, MP_CRYPTO_FRODO_PUB - 1, ssR, MP_CRYPTO_FRODO_SS, ctR, MP_CRYPTO_FRODO_CT) != 0 || ssR[0] != 0xa5 || ctR[0] != 0x5a)
				return(host_fail("frodo encaps_rng short"));
			if(mp_crypto_frodo_encaps_rng(pub, MP_CRYPTO_FRODO_PUB, ssR, MP_CRYPTO_FRODO_SS, ctR, MP_CRYPTO_FRODO_CT) != MP_CRYPTO_FRODO_CT)
				return(host_fail("frodo encaps_rng"));
			if(mp_crypto_frodo_decaps(priv, MP_CRYPTO_FRODO_PRIV, ctR, MP_CRYPTO_FRODO_CT, ssB, MP_CRYPTO_FRODO_SS) != YES || memcmp(ssB, ssR, MP_CRYPTO_FRODO_SS) != 0)
				return(host_fail("frodo encaps_rng decaps"));
			memset(ss2, 0xa5, sizeof(ss2));
			if(mp_crypto_frodo_decaps(priv, MP_CRYPTO_FRODO_PRIV, ct, MP_CRYPTO_FRODO_CT - 1, ss2, MP_CRYPTO_FRODO_SS) != NO || ss2[0] != 0xa5)
				return(host_fail("frodo short ct"));
			if(mp_crypto_frodo_decaps(NULL, MP_CRYPTO_FRODO_PRIV, ct, MP_CRYPTO_FRODO_CT, ss2, MP_CRYPTO_FRODO_SS) != NO || ss2[0] != 0xa5)
				return(host_fail("frodo null"));
			if(mp_crypto_frodo_decaps(priv, MP_CRYPTO_FRODO_PRIV - 1, ct, MP_CRYPTO_FRODO_CT, ss2, MP_CRYPTO_FRODO_SS) != NO || ss2[0] != 0xa5)
				return(host_fail("frodo short priv"));
			if(mp_crypto_frodo_decaps(priv, MP_CRYPTO_FRODO_PRIV, ct, MP_CRYPTO_FRODO_CT, ss2, MP_CRYPTO_FRODO_SS - 1) != NO || ss2[0] != 0xa5)
				return(host_fail("frodo short ss"));
			if(mp_crypto_frodo_encaps(pub, MP_CRYPTO_FRODO_PUB - 1, kem_at(i, 1), MP_CRYPTO_FRODO_COINS, ss2, MP_CRYPTO_FRODO_SS, ct, MP_CRYPTO_FRODO_CT) != 0 || ss2[0] != 0xa5)
				return(host_fail("frodo encaps short pub"));
			if(mp_crypto_frodo_encaps(pub, MP_CRYPTO_FRODO_PUB, kem_at(i, 1), MP_CRYPTO_FRODO_COINS, ss2, MP_CRYPTO_FRODO_SS - 1, ct, MP_CRYPTO_FRODO_CT) != 0 || ss2[0] != 0xa5)
				return(host_fail("frodo encaps short ss"));
			if(mp_crypto_frodo_encaps(pub, MP_CRYPTO_FRODO_PUB, kem_at(i, 1), MP_CRYPTO_FRODO_COINS, ss2, MP_CRYPTO_FRODO_SS, ct, MP_CRYPTO_FRODO_CT - 1) != 0 || ss2[0] != 0xa5)
				return(host_fail("frodo encaps short ct"));
			if(mp_crypto_frodo_keypair(kem_at(i, 0), MP_CRYPTO_FRODO_SEED, priv, MP_CRYPTO_FRODO_PRIV - 1, pub, MP_CRYPTO_FRODO_PUB) != FALSE)
				return(host_fail("frodo keypair short priv"));
			if(mp_crypto_frodo_keypair(kem_at(i, 0), MP_CRYPTO_FRODO_SEED, priv, MP_CRYPTO_FRODO_PRIV, pub, MP_CRYPTO_FRODO_PUB - 1) != FALSE)
				return(host_fail("frodo keypair short pub"));
			priv[FRODO_PKH_LAST] ^= 1;
			if(mp_crypto_frodo_decaps(priv, MP_CRYPTO_FRODO_PRIV, ct, MP_CRYPTO_FRODO_CT, ss2, MP_CRYPTO_FRODO_SS) != NO || ss2[0] != 0xa5)
				return(host_fail("frodo stored hash"));
			priv[FRODO_PKH_LAST] ^= 1;
			priv[MP_CRYPTO_FRODO_SS + 100] ^= 1;
			if(mp_crypto_frodo_decaps(priv, MP_CRYPTO_FRODO_PRIV, ct, MP_CRYPTO_FRODO_CT, ss2, MP_CRYPTO_FRODO_SS) != NO || ss2[0] != 0xa5)
				return(host_fail("frodo embedded pk"));
			priv[MP_CRYPTO_FRODO_SS + 100] ^= 1;
			for(r = 0; r < sizeof(flip) / sizeof(flip[0]); r++) {
				if(!flip[r])
					continue;
				ct[flip[r] - 1] ^= 1;
				if(mp_crypto_frodo_decaps(priv, MP_CRYPTO_FRODO_PRIV, ct, MP_CRYPTO_FRODO_CT, ss2, MP_CRYPTO_FRODO_SS) != YES || memcmp(ss2, ss, MP_CRYPTO_FRODO_SS) == 0)
					return(host_fail("frodo flip"));
#ifdef MP_CRYPTO_SCA
				_ss_of(rej, ct, std);
#else
				_ss_of(rej, ct, priv);
#endif
				if(memcmp(ss2, rej, MP_CRYPTO_FRODO_SS) != 0)
					return(host_fail("frodo rejection is not SHAKE(ct || s)"));
				if(mp_crypto_frodo_decaps(priv, MP_CRYPTO_FRODO_PRIV, ct, MP_CRYPTO_FRODO_CT, ss2, MP_CRYPTO_FRODO_SS) != YES || memcmp(ss2, rej, MP_CRYPTO_FRODO_SS) != 0)
					return(host_fail("frodo flip again"));
				ct[flip[r] - 1] ^= 1;
			}
			if(mp_crypto_frodo_decaps(priv, MP_CRYPTO_FRODO_PRIV, ct, MP_CRYPTO_FRODO_CT, ss2, MP_CRYPTO_FRODO_SS) != YES || memcmp(ss2, ss, MP_CRYPTO_FRODO_SS) != 0)
				return(host_fail("frodo restored ct"));
#ifdef MP_CRYPTO_SCA
			back[0] = 0x5a;
			if(mp_crypto_frodo_priv_export(priv, MP_CRYPTO_FRODO_PRIV, back, sizeof(back) - 1) != FALSE || back[0] != 0x5a)
				return(host_fail("frodo export short"));
			snap[0] = 0x5a;
			if(mp_crypto_frodo_priv_import(std, MP_CRYPTO_FRODO_PRIV_STD - 1, snap, sizeof(snap)) != FALSE || snap[0] != 0x5a)
				return(host_fail("frodo import short"));
			memcpy(snap, priv, sizeof(priv));
			memset(ss2, 0xa5, sizeof(ss2));
			test_mask_entropy_fail = 1;
			if(mp_crypto_frodo_decaps(priv, MP_CRYPTO_FRODO_PRIV, ct, MP_CRYPTO_FRODO_CT, ss2, MP_CRYPTO_FRODO_SS) != NO || ss2[0] != 0xa5 || memcmp(priv, snap, sizeof(priv)) != 0) {
				test_mask_entropy_fail = 0;
				return(host_fail("frodo entropy"));
			}
			if(mp_crypto_frodo_priv_import(std, MP_CRYPTO_FRODO_PRIV_STD, snap, sizeof(snap)) != FALSE || memcmp(priv, snap, sizeof(priv)) != 0) {
				test_mask_entropy_fail = 0;
				return(host_fail("frodo import entropy"));
			}
			snap[0] = 0x5a;
			if(mp_crypto_frodo_keypair(kem_at(i, 0), MP_CRYPTO_FRODO_SEED, snap, sizeof(snap), pub, sizeof(pub)) != FALSE || snap[0] != 0x5a) {
				test_mask_entropy_fail = 0;
				return(host_fail("frodo keygen entropy"));
			}
#if MP_CRYPTO_SCA_ENCAPS
			{
				uint8_t c0 = ct[0];

				ss2[0] = 0xa5;
				if(mp_crypto_frodo_encaps(pub, sizeof(pub), kem_at(i, 1), MP_CRYPTO_FRODO_COINS, ss2, sizeof(ss2), ct, sizeof(ct)) != 0 || ss2[0] != 0xa5 || ct[0] != c0) {
					test_mask_entropy_fail = 0;
					return(host_fail("frodo encaps entropy"));
				}
			}
#endif
			test_mask_entropy_fail = 0;
#endif
			slot[0] = 0x5a;
			memset(ss2, 0xa5, sizeof(ss2));
			if(mp_crypto_frodo_decaps_to(priv, sizeof(priv), NULL, sizeof(slot), ct, sizeof(ct), ss2, sizeof(ss2)) != NO || ss2[0] != 0xa5)
				return(host_fail("frodo decaps_to null"));
			if(mp_crypto_frodo_decaps_to(priv, sizeof(priv), slot, sizeof(slot) - 1, ct, sizeof(ct), ss2, sizeof(ss2)) != NO || ss2[0] != 0xa5 || slot[0] != 0x5a)
				return(host_fail("frodo decaps_to short"));
#ifdef MP_CRYPTO_SCA
			memcpy(snap, priv, sizeof(priv));
#endif
			if(mp_crypto_frodo_decaps_to(priv, sizeof(priv), slot, sizeof(slot), ct, sizeof(ct), ss2, sizeof(ss2)) != YES || memcmp(ss2, ss, MP_CRYPTO_FRODO_SS) != 0)
				return(host_fail("frodo decaps_to"));
#ifdef MP_CRYPTO_SCA
			if(memcmp(priv, snap, sizeof(priv)) != 0)
				return(host_fail("frodo decaps_to priv"));
			if(memcmp(slot, priv, sizeof(priv)) == 0)
				return(host_fail("frodo decaps_to shares"));
			if(mp_crypto_frodo_priv_export(slot, sizeof(slot), back, sizeof(back)) != TRUE || memcmp(back, std, sizeof(std)) != 0)
				return(host_fail("frodo decaps_to export"));
#else
			if(memcmp(slot, priv, sizeof(priv)) != 0)
				return(host_fail("frodo decaps_to copy"));
#endif
			if(mp_crypto_frodo_decaps_to(priv, sizeof(priv), priv, sizeof(priv), ct, sizeof(ct), ss2, sizeof(ss2)) != YES || memcmp(ss2, ss, MP_CRYPTO_FRODO_SS) != 0)
				return(host_fail("frodo decaps_to inplace"));
#ifdef MP_CRYPTO_SCA
			if(mp_crypto_frodo_priv_export(priv, sizeof(priv), back, sizeof(back)) != TRUE || memcmp(back, std, sizeof(std)) != 0)
				return(host_fail("frodo decaps_to inplace export"));
#endif
			flipped = 1;
		}
		host_valid_n++;
	}
	if(!flipped)
		return(host_fail("frodo no vector"));
	host_report("frodo");
	return(0);
}
