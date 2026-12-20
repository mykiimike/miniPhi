/* Shared by l2.c, l3.c and l5.c.
 * Verify is empty-context only. Sign vectors are deterministic (rnd = 0). */

#if MP_CRYPTO_MLDSA_LEVEL == 2
	#include "mldsa44.h"
	#include "mldsa44_sign.h"
	#define V_COUNT MLDSA44_COUNT
	#define v_vec mldsa44_vec
	#define v_at mldsa44_at
	#define S_COUNT MLDSA44S_COUNT
	#define s_vec mldsa44s_vec
	#define s_at mldsa44s_at
#elif MP_CRYPTO_MLDSA_LEVEL == 3
	#include "mldsa65.h"
	#include "mldsa65_sign.h"
	#define V_COUNT MLDSA65_COUNT
	#define v_vec mldsa65_vec
	#define v_at mldsa65_at
	#define S_COUNT MLDSA65S_COUNT
	#define s_vec mldsa65s_vec
	#define s_at mldsa65s_at
#elif MP_CRYPTO_MLDSA_LEVEL == 5
	#include "mldsa87.h"
	#include "mldsa87_sign.h"
	#define V_COUNT MLDSA87_COUNT
	#define v_vec mldsa87_vec
	#define v_at mldsa87_at
	#define S_COUNT MLDSA87S_COUNT
	#define s_vec mldsa87s_vec
	#define s_at mldsa87s_at
#else
	#error MP_CRYPTO_MLDSA_LEVEL
#endif

#ifdef MP_CRYPTO_SCA
/* Masked HighBits, LowBits and the norm bit against the unmasked helpers. */
static int sca_one(mp_crypto_mask_rng_t *rng, uint32_t r) {
	uint32_t x[2], h[2], l[2];
	uint32_t bad[2];
	uint32_t href, opened;
	int32_t lref;
	uint32_t bound = (uint32_t)(MP_CRYPTO_MLDSA_GAMMA2 - MP_CRYPTO_MLDSA_BETA);

	x[1] = _sca_uniform_q(rng);
	x[0] = _submod(r, x[1]);
	_sca_high(rng, h, x[0], x[1]);
	href = _highbits(r);
	if((h[0] ^ h[1]) != href) {
		fprintf(stderr, "high r=%u got %u want %u\n", r, h[0] ^ h[1], href);
		return(1);
	}
	_sca_low(rng, l, x[0], x[1]);
	lref = _lowbits(r);
	if((int32_t)(l[0] ^ l[1]) != lref) {
		fprintf(stderr, "low r=%u got %d want %d\n", r, (int32_t)(l[0] ^ l[1]), lref);
		return(1);
	}
	bad[0] = 0;
	bad[1] = 0;
	_sca_abs_exceed(rng, bad, l, bound);
	opened = (bad[0] ^ bad[1]) & 1u;
	if(opened != _abs_ge(lref, bound)) {
		fprintf(stderr, "abs r=%u bit %u\n", r, opened);
		return(1);
	}
	bad[0] = 0;
	bad[1] = 0;
	_sca_mod_exceed(rng, bad, x[0], x[1], bound);
	opened = (bad[0] ^ bad[1]) & 1u;
	{
		uint32_t ge = r >= bound;
		uint32_t le = r <= (uint32_t)_Q - bound;

		if(opened != (ge & le)) {
			fprintf(stderr, "mod r=%u bit %u\n", r, opened);
			return(1);
		}
	}
	return(0);
}

static int sca_eta_one(mp_crypto_mask_rng_t *rng, uint32_t nib) {
	uint32_t nshare[2], z[2], ar[2];
	uint32_t accept, opened;
	int32_t ref = _coeffhalf((uint8_t)nib);
	int want = ref <= (int32_t)MP_CRYPTO_MLDSA_ETA;

	nshare[1] = mp_crypto_mask_word(rng) & 15u;
	nshare[0] = nib ^ nshare[1];
	accept = _sca_eta(rng, z, nshare);
	_sca_signed_to_arith(rng, ar, z);
	opened = (ar[0] + ar[1]) % (uint32_t)_Q;
	if(accept != (uint32_t)want)
		return(1);
	if(want) {
		uint32_t expect = _modq_i(ref);

		if(opened != expect) {
			fprintf(stderr, "eta nib %u got %u want %u\n", nib, opened, expect);
			return(1);
		}
	}
	return(0);
}

static int sca_p2(mp_crypto_mask_rng_t *rng, uint32_t r) {
	uint32_t x1 = _sca_uniform_q(rng);
	uint32_t x0 = _submod(r, x1);
	uint32_t t1, t0[2], sum;
	uint32_t ref1;
	int32_t ref0;

	_power2round(r, &ref1, &ref0);
	_sca_power2round(rng, &t1, t0, x0, x1);
	sum = _addmod(t0[0], t0[1]);
	if(t1 != ref1 || _cmod((int32_t)sum) != ref0) {
		fprintf(stderr, "p2 r=%u t1 %u/%u t0 %d/%d\n", r, t1, ref1, _cmod((int32_t)sum), ref0);
		return(1);
	}
	return(0);
}

static int sca_field(void) {
	mp_crypto_mask_rng_t rng;
	uint32_t r;
	uint32_t edge[8];
	unsigned int i;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(host_fail("mldsa sca entropy"));
	edge[0] = 0;
	edge[1] = 1;
	edge[2] = 127;
	edge[3] = (uint32_t)_G2;
	edge[4] = (uint32_t)MP_CRYPTO_MLDSA_GAMMA2;
	edge[5] = (uint32_t)((_Q - 1) / 2);
	edge[6] = (uint32_t)_Q - 1u;
	edge[7] = (uint32_t)_Q / 2u;
	for(i = 0; i < 8; i++) {
		if(sca_one(&rng, edge[i])) {
			mp_crypto_mask_stop(&rng);
			return(host_fail("mldsa sca edge"));
		}
	}
	for(r = 0; r < (uint32_t)_Q; r += 20011u) {
		if(sca_one(&rng, r) || sca_p2(&rng, r)) {
			mp_crypto_mask_stop(&rng);
			return(host_fail("mldsa sca field"));
		}
	}
	for(r = 0; r < 16u; r++) {
		if(sca_eta_one(&rng, r)) {
			mp_crypto_mask_stop(&rng);
			return(host_fail("mldsa sca eta"));
		}
	}
	mp_crypto_mask_stop(&rng);
	return(0);
}
#endif

int main(void) {
	unsigned int i;
	uint8_t priv[MP_CRYPTO_MLDSA_PRIV];
	uint8_t pub[MP_CRYPTO_MLDSA_PK_SIZE];
	uint8_t sig[MP_CRYPTO_MLDSA_SIG_SIZE];
	uint8_t badpk[MP_CRYPTO_MLDSA_PK_SIZE];
	uint8_t msg[4096];
	int flipped = 0;

#ifdef MP_CRYPTO_SCA
	if(sca_field())
		return(1);
#endif
	for(i = 0; i < V_COUNT; i++) {
		int accepted = 0;

		if(v_vec[i].n[0] == MP_CRYPTO_MLDSA_PK_SIZE) {
			const uint8_t *m = v_vec[i].n[1] ? v_at(i, 1) : NULL;

			accepted = mp_crypto_mldsa_verify(v_at(i, 0), m, v_vec[i].n[1], v_at(i, 2), v_vec[i].n[2]) == YES;
		}
		else if(v_vec[i].result == 1)
			return(host_fail("mldsa pk"));
		if(host_expect("mldsa", v_vec[i].result, accepted)) {
			fprintf(stderr, "id %u\n", v_vec[i].id);
			return(1);
		}
		if(accepted && !flipped && v_vec[i].n[2] == MP_CRYPTO_MLDSA_SIG_SIZE) {
			memcpy(sig, v_at(i, 2), MP_CRYPTO_MLDSA_SIG_SIZE);
			sig[0] ^= 1;
			if(mp_crypto_mldsa_verify(v_at(i, 0), v_at(i, 1), v_vec[i].n[1], sig, MP_CRYPTO_MLDSA_SIG_SIZE) == YES)
				return(host_fail("mldsa sig"));
			if(v_vec[i].n[1] && v_vec[i].n[1] < sizeof(msg)) {
				memcpy(msg, v_at(i, 1), v_vec[i].n[1]);
				msg[0] ^= 1;
				if(mp_crypto_mldsa_verify(v_at(i, 0), msg, v_vec[i].n[1], v_at(i, 2), MP_CRYPTO_MLDSA_SIG_SIZE) == YES)
					return(host_fail("mldsa msg"));
			}
			memcpy(badpk, v_at(i, 0), MP_CRYPTO_MLDSA_PK_SIZE);
			badpk[0] ^= 1;
			if(mp_crypto_mldsa_verify(badpk, v_at(i, 1), v_vec[i].n[1], v_at(i, 2), MP_CRYPTO_MLDSA_SIG_SIZE) == YES)
				return(host_fail("mldsa pk flip"));
			flipped = 1;
		}
	}
	if(!flipped)
		return(host_fail("mldsa no vector"));
	for(i = 0; i < S_COUNT; i++) {
		unsigned int n;
		uint8_t rnd[32];

		if(s_vec[i].n[0] != 32 || s_vec[i].n[2] != MP_CRYPTO_MLDSA_SIG_SIZE)
			return(host_fail("mldsa sign shape"));
		if(mp_crypto_mldsa_keypair(s_at(i, 0), 32, priv, pub) != TRUE)
			return(host_fail("mldsa keypair"));
		if(mp_crypto_mldsa_verify(pub, s_at(i, 1), s_vec[i].n[1], s_at(i, 2), s_vec[i].n[2]) != YES)
			return(host_fail("mldsa sign verify"));
		memset(rnd, 0, sizeof(rnd));
		n = mp_crypto_mldsa_sign_rnd(priv, s_at(i, 1), s_vec[i].n[1], rnd, sig);
		if(n != MP_CRYPTO_MLDSA_SIG_SIZE || memcmp(sig, s_at(i, 2), n) != 0)
			return(host_fail("mldsa sign"));
		if(i == 0) {
			uint8_t hedged[32];

			memset(hedged, 0, sizeof(hedged));
			hedged[0] = 1;
			n = mp_crypto_mldsa_sign_rnd(priv, s_at(i, 1), s_vec[i].n[1], hedged, sig);
			if(n != MP_CRYPTO_MLDSA_SIG_SIZE || memcmp(sig, s_at(i, 2), n) == 0)
				return(host_fail("mldsa rnd"));
			if(mp_crypto_mldsa_verify(pub, s_at(i, 1), s_vec[i].n[1], sig, n) != YES)
				return(host_fail("mldsa rnd verify"));
#ifndef SUPPORT_COMMON_CRYPTO_RNG
			n = mp_crypto_mldsa_sign(priv, s_at(i, 1), s_vec[i].n[1], sig);
			if(n != MP_CRYPTO_MLDSA_SIG_SIZE || memcmp(sig, s_at(i, 2), n) != 0)
				return(host_fail("mldsa sign det"));
#endif
		}
		host_valid_n++;
	}
#ifdef MP_CRYPTO_SCA
	{
		uint8_t saved[MP_CRYPTO_MLDSA_SIG_SIZE];
		uint8_t m[1] = { 0x61 };
		uint8_t rnd0[32];
		unsigned int n;

		memset(rnd0, 0, sizeof(rnd0));
		memset(sig, 0x5a, sizeof(sig));
		memcpy(saved, sig, sizeof(sig));
		test_mask_entropy_fail = 1;
		n = mp_crypto_mldsa_sign_rnd(priv, m, 1, rnd0, sig);
		if(n != 0 || memcmp(sig, saved, sizeof(sig)) != 0) {
			test_mask_entropy_fail = 0;
			return(host_fail("mldsa entropy"));
		}
		n = mp_crypto_mldsa_sign(priv, m, 1, sig);
		test_mask_entropy_fail = 0;
		if(n != 0 || memcmp(sig, saved, sizeof(sig)) != 0)
			return(host_fail("mldsa entropy sign"));
		n = mp_crypto_mldsa_sign_rnd(priv, m, 1, rnd0, sig);
		if(n != MP_CRYPTO_MLDSA_SIG_SIZE || mp_crypto_mldsa_verify(pub, m, 1, sig, n) != YES)
			return(host_fail("mldsa entropy recover"));
	}
	{
		uint8_t fips_priv[MP_CRYPTO_MLDSA_SK_SIZE];
		uint8_t fips_pub[MP_CRYPTO_MLDSA_PK_SIZE];
		uint8_t plain[MP_CRYPTO_MLDSA_SK_SIZE];
		uint8_t again[MP_CRYPTO_MLDSA_SK_SIZE];
		uint8_t imported[MP_CRYPTO_MLDSA_PRIV];
		uint8_t snap[MP_CRYPTO_MLDSA_PRIV];
		uint8_t alt[MP_CRYPTO_MLDSA_PRIV];
		uint8_t rnd0[32];
		unsigned int n;

		memset(rnd0, 0, sizeof(rnd0));
		for(i = 0; i < S_COUNT; i++) {
			unsigned int slot;
			mp_crypto_lock_t key;
			struct _mldsa_ws *ws;
			mp_ret_t ok;

			key = mp_crypto_pool_take(&_mldsa_pool, &slot);
			ws = &_mldsa_ws[slot];
			ok = _mldsa_keypair_fips(ws, s_at(i, 0), 32, fips_priv, fips_pub);
			mp_crypto_pool_give(&_mldsa_pool, slot, key);
			if(ok != TRUE)
				return(host_fail("mldsa fips key"));
			if(mp_crypto_mldsa_keypair(s_at(i, 0), 32, priv, pub) != TRUE)
				return(host_fail("mldsa masked key"));
			if(memcmp(pub, fips_pub, MP_CRYPTO_MLDSA_PK_SIZE) != 0)
				return(host_fail("mldsa masked pub"));
			if(mp_crypto_mldsa_priv_export(priv, MP_CRYPTO_MLDSA_PRIV, plain, sizeof(plain)) != TRUE)
				return(host_fail("mldsa export"));
			if(memcmp(plain, fips_priv, MP_CRYPTO_MLDSA_SK_SIZE) != 0)
				return(host_fail("mldsa export fips"));
			if(mp_crypto_mldsa_priv_import(plain, MP_CRYPTO_MLDSA_SK_SIZE, imported, sizeof(imported)) != TRUE)
				return(host_fail("mldsa import"));
			if(mp_crypto_mldsa_priv_export(imported, MP_CRYPTO_MLDSA_PRIV, again, sizeof(again)) != TRUE)
				return(host_fail("mldsa export again"));
			if(memcmp(again, plain, MP_CRYPTO_MLDSA_SK_SIZE) != 0)
				return(host_fail("mldsa roundtrip"));
			n = mp_crypto_mldsa_sign_rnd(imported, s_at(i, 1), s_vec[i].n[1], rnd0, sig);
			if(n != MP_CRYPTO_MLDSA_SIG_SIZE || memcmp(sig, s_at(i, 2), n) != 0)
				return(host_fail("mldsa import sign"));
		}
		i = S_COUNT - 1;
		memcpy(snap, priv, sizeof(snap));
		n = mp_crypto_mldsa_sign_to(priv, alt, s_at(i, 1), s_vec[i].n[1], sig);
		if(n != MP_CRYPTO_MLDSA_SIG_SIZE || memcmp(sig, s_at(i, 2), n) != 0)
			return(host_fail("mldsa sign_to"));
		if(memcmp(priv, snap, sizeof(snap)) != 0)
			return(host_fail("mldsa sign_to priv"));
		if(memcmp(alt, snap, sizeof(alt)) == 0)
			return(host_fail("mldsa sign_to same"));
		if(mp_crypto_mldsa_priv_export(alt, MP_CRYPTO_MLDSA_PRIV, again, sizeof(again)) != TRUE)
			return(host_fail("mldsa sign_to export"));
		if(memcmp(again, plain, MP_CRYPTO_MLDSA_SK_SIZE) != 0)
			return(host_fail("mldsa sign_to fips"));
		n = mp_crypto_mldsa_sign_rnd(alt, s_at(i, 1), s_vec[i].n[1], rnd0, sig);
		if(n != MP_CRYPTO_MLDSA_SIG_SIZE || memcmp(sig, s_at(i, 2), n) != 0)
			return(host_fail("mldsa sign_to again"));
		memcpy(snap, priv, sizeof(snap));
		n = mp_crypto_mldsa_sign_rnd(priv, s_at(i, 1), s_vec[i].n[1], rnd0, sig);
		if(n != MP_CRYPTO_MLDSA_SIG_SIZE || memcmp(priv, snap, sizeof(snap)) == 0)
			return(host_fail("mldsa refresh"));
		if(mp_crypto_mldsa_priv_export(priv, MP_CRYPTO_MLDSA_PRIV, again, sizeof(again)) != TRUE || memcmp(again, plain, MP_CRYPTO_MLDSA_SK_SIZE) != 0)
			return(host_fail("mldsa refresh fips"));
		memset(priv, 0x5a, sizeof(priv));
		memset(pub, 0x5a, sizeof(pub));
		memset(alt, 0x5a, sizeof(alt));
		memset(sig, 0x5a, sizeof(sig));
		memset(plain, 0x5a, sizeof(plain));
		test_mask_entropy_fail = 1;
		if(mp_crypto_mldsa_keypair(s_at(0, 0), 32, priv, pub) != FALSE || priv[0] != 0x5a || pub[0] != 0x5a)
			return(host_fail("mldsa entropy key"));
		if(mp_crypto_mldsa_priv_import(fips_priv, MP_CRYPTO_MLDSA_SK_SIZE, priv, sizeof(priv)) != FALSE || priv[0] != 0x5a)
			return(host_fail("mldsa entropy import"));
		if(mp_crypto_mldsa_priv_export(snap, MP_CRYPTO_MLDSA_PRIV, plain, sizeof(plain)) != FALSE || plain[0] != 0x5a)
			return(host_fail("mldsa entropy export"));
		if(mp_crypto_mldsa_sign_to(snap, alt, s_at(0, 1), s_vec[0].n[1], sig) != 0 || alt[0] != 0x5a || sig[0] != 0x5a)
			return(host_fail("mldsa entropy sign_to"));
		test_mask_entropy_fail = 0;
		if(mp_crypto_mldsa_keypair(s_at(0, 0), 32, priv, pub) != TRUE)
			return(host_fail("mldsa entropy key after"));
		if(mp_crypto_mldsa_priv_import(NULL, MP_CRYPTO_MLDSA_SK_SIZE, priv, sizeof(priv)) != FALSE)
			return(host_fail("mldsa import null"));
		if(mp_crypto_mldsa_priv_export(priv, MP_CRYPTO_MLDSA_PRIV - 1, plain, sizeof(plain)) != FALSE)
			return(host_fail("mldsa export size"));
	}
#endif
#ifndef MP_CRYPTO_SCA
	{
		uint8_t snap[MP_CRYPTO_MLDSA_PRIV];
		uint8_t alt[MP_CRYPTO_MLDSA_PRIV];
		uint8_t rnd0[32];
		unsigned int n;

		i = S_COUNT - 1;
		memset(rnd0, 0, sizeof(rnd0));
		memcpy(snap, priv, sizeof(snap));
		memset(alt, 0x5a, sizeof(alt));
		n = mp_crypto_mldsa_sign_to(priv, alt, s_at(i, 1), s_vec[i].n[1], sig);
		if(n != MP_CRYPTO_MLDSA_SIG_SIZE || memcmp(sig, s_at(i, 2), n) != 0)
			return(host_fail("mldsa sign_to"));
		if(memcmp(priv, snap, sizeof(snap)) != 0 || memcmp(alt, snap, sizeof(alt)) != 0)
			return(host_fail("mldsa sign_to copy"));
		n = mp_crypto_mldsa_sign_rnd(alt, s_at(i, 1), s_vec[i].n[1], rnd0, sig);
		if(n != MP_CRYPTO_MLDSA_SIG_SIZE || memcmp(sig, s_at(i, 2), n) != 0)
			return(host_fail("mldsa sign_to again"));
	}
#endif
	host_report("mldsa");
	return(0);
}
