/* cttaint-sca */
/* SLH-DSA-SHA2-128s. Without MP_CRYPTO_SCA this is a full deterministic
 * sign: keygen on a clean seed, then SK.seed and SK.prf poisoned.
 * With MP_CRYPTO_SCA a full 128s sign does not finish inside the harness
 * limit. The masked build poisons SK.seed and SK.prf and runs the pieces
 * sign actually calls: PRF_msg, one WOTS+ signature on layer 0, and one
 * FORS tree (the i = 0 iteration of fors_sign, including its auth path).
 * MP_CRYPTO_SCA_HASHSIG 0 also runs keygen, whose chains are plain SHA-256.
 * At 1 a full keygen is the top XMSS tree on masked chains and does not
 * fit; that build (common/test/cttaint/slh_hashsig.c) opens one WOTS+
 * public leaf instead. Published bytes are mp_ct_public_mem'd where sign
 * and keygen publish them, then ct_use'd.
 */

#ifdef CTTAINT_SLH_HASHSIG
	#define MP_CRYPTO_SCA_HASHSIG 1
#endif

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_CT
#define MP_CRYPTO_SLH_DETERMINISTIC
#define SUPPORT_COMMON_CRYPTO_SIGN_SLH
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/slh.h>
#include "harness.h"

#define _sha256_k _phi_sha256_k
#define _sha256_iv _phi_sha256_iv
#define _sha256_block _phi_sha256_block
#include "../../crypto/hash/sha256/sha256.c"
#undef _sha256_k
#undef _sha256_iv
#undef _sha256_block
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include "../../crypto/sign/slh/slh.c"
#pragma clang diagnostic pop

#ifdef MP_CRYPTO_SCA
/* One FORS tree, the same steps fors_sign takes for i = 0. */
static void slh_taint_fors_tree(uint8_t *sig, const uint8_t md[21],
		const uint8_t skseed[MP_CRYPTO_SLH_N], const uint8_t pkseed[MP_CRYPTO_SLH_N]) {
	uint32_t idx[MP_CRYPTO_SLH_K];
	mp_crypto_slh_adrs_t adrs;
	unsigned int j;

	slh_base_2b(md, MP_CRYPTO_SLH_A, idx, MP_CRYPTO_SLH_K);
	adrs_zero(&adrs);
	adrs_set_layer(&adrs, 0);
	adrs_set_tree(&adrs, 1);
	adrs_set_type_clear(&adrs, MP_CRYPTO_SLH_ADRS_FORS_TREE);
	adrs_set_keypair(&adrs, 0);
#if MP_CRYPTO_SCA_HASHSIG
	{
		uint8_t s0[MP_CRYPTO_SLH_N], s1[MP_CRYPTO_SLH_N];

		(void)skseed;
		slh_fors_sk_shares(s0, s1, pkseed, &adrs, idx[0]);
		_slh_recombine(sig, s0, s1, MP_CRYPTO_SLH_N);
		mp_crypto_wipe(s0, sizeof(s0));
		mp_crypto_wipe(s1, sizeof(s1));
	}
#else
	slh_fors_skGen(sig, skseed, pkseed, &adrs, idx[0]);
#endif
	mp_ct_public_mem(sig, MP_CRYPTO_SLH_N);
	for(j = 0; j < MP_CRYPTO_SLH_A; j++) {
		uint32_t sib = (idx[0] >> j) ^ 1;

		slh_fors_node(sig + (j + 1) * MP_CRYPTO_SLH_N, sib, j, skseed, pkseed, &adrs);
		mp_ct_public_mem(sig + (j + 1) * MP_CRYPTO_SLH_N, MP_CRYPTO_SLH_N);
	}
}

static int slh_taint_masked(void) {
	static uint8_t seed[48];
	static uint8_t priv[MP_CRYPTO_SLH_SK_SIZE];
	static uint8_t pub[MP_CRYPTO_SLH_PK_SIZE];
	static uint8_t wots[MP_CRYPTO_SLH_LEN * MP_CRYPTO_SLH_N];
	static uint8_t fors[(MP_CRYPTO_SLH_A + 1) * MP_CRYPTO_SLH_N];
	static uint8_t rnd[MP_CRYPTO_SLH_N];
	static uint8_t opt[MP_CRYPTO_SLH_N];
	static uint8_t wm[MP_CRYPTO_SLH_N];
	static uint8_t md[21];
	static uint8_t leaf[MP_CRYPTO_SLH_N];
	static const uint8_t msg[7] = { 'm', 'i', 'n', 'i', 'P', 'h', 'i' };
	const uint8_t *skseed;
	const uint8_t *skprf;
	const uint8_t *pkseed;
	mp_crypto_slh_adrs_t adrs;

	ct_set(seed, sizeof(seed), 0x11);
	ct_set(priv, sizeof(priv), 0);
	ct_set(pub, sizeof(pub), 0);
	ct_set(wots, sizeof(wots), 0);
	ct_set(fors, sizeof(fors), 0);
	ct_set(rnd, sizeof(rnd), 0);
	ct_set(opt, sizeof(opt), 0x22);
	ct_set(wm, sizeof(wm), 0x33);
	ct_set(md, sizeof(md), 0x44);
	ct_set(leaf, sizeof(leaf), 0);
	/* SK.seed and SK.prf. PK.seed stays public: it is an address input. */
	ct_poison(seed, MP_CRYPTO_SLH_N * 2);
#if !MP_CRYPTO_SCA_HASHSIG
	if(mp_crypto_slh_keypair(seed, sizeof(seed), priv, pub) != TRUE) {
		fprintf(stderr, "slh keypair failed\n");
		return(2);
	}
	ct_public(pub, sizeof(pub));
	ct_use(pub, sizeof(pub));
#else
	memcpy(priv, seed, 48);
	{
		adrs_zero(&adrs);
		adrs_set_layer(&adrs, MP_CRYPTO_SLH_D - 1);
		if(_slh_sca_open(priv, priv + MP_CRYPTO_SLH_N) != TRUE) {
			fprintf(stderr, "slh sca open failed\n");
			return(2);
		}
		slh_xmss_node(leaf, 0, 0, priv, priv + 2 * MP_CRYPTO_SLH_N, &adrs);
		mp_ct_public_mem(leaf, MP_CRYPTO_SLH_N);
		_slh_sca_close();
		ct_use(leaf, sizeof(leaf));
	}
#endif
	skseed = priv;
	skprf = priv + MP_CRYPTO_SLH_N;
	pkseed = priv + 2 * MP_CRYPTO_SLH_N;
	ct_poison(priv, MP_CRYPTO_SLH_N * 2);
	if(_slh_sca_open(skseed, skprf) != TRUE) {
		fprintf(stderr, "slh sca open failed\n");
		return(3);
	}
	slh_prf_msg(rnd, skprf, opt, msg, sizeof(msg));
	ct_use(rnd, sizeof(rnd));
	adrs_zero(&adrs);
	adrs_set_layer(&adrs, 0);
	adrs_set_tree(&adrs, 1);
	slh_wots_sign(wots, wm, 0, skseed, pkseed, &adrs);
	ct_use(wots, sizeof(wots));
	slh_taint_fors_tree(fors, md, skseed, pkseed);
	ct_use(fors, sizeof(fors));
	_slh_sca_close();
	return(0);
}
#endif

int main(void) {
#ifdef MP_CRYPTO_SCA
	return(slh_taint_masked());
#else
	static uint8_t seed[48];
	static uint8_t priv[MP_CRYPTO_SLH_SK_SIZE];
	static uint8_t pub[MP_CRYPTO_SLH_PK_SIZE];
	static uint8_t sig[MP_CRYPTO_SLH_SIG_SIZE];
	static const uint8_t msg[7] = { 'm', 'i', 'n', 'i', 'P', 'h', 'i' };

	ct_set(seed, sizeof(seed), 0x11);
	ct_set(priv, sizeof(priv), 0);
	ct_set(pub, sizeof(pub), 0);
	ct_set(sig, sizeof(sig), 0);
	if(mp_crypto_slh_keypair(seed, sizeof(seed), priv, pub) != TRUE) {
		fprintf(stderr, "slh keypair failed\n");
		return(2);
	}
	ct_poison(priv, MP_CRYPTO_SLH_N * 2);
	if(mp_crypto_slh_sign(priv, msg, sizeof(msg), sig) != MP_CRYPTO_SLH_SIG_SIZE) {
		fprintf(stderr, "slh sign failed\n");
		return(3);
	}
	ct_public(sig, sizeof(sig));
	ct_use(sig, sizeof(sig));
	return(0);
#endif
}
