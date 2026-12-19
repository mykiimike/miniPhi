/* Shared host checks. The including file sets MP_CRYPTO_MAYO_SET. */

static int rng_used;
static int rng_fail;

mp_ret_t mp_crypto_rng_bytes(void *p, unsigned int n) {
	if(rng_fail || n != sizeof(kat_R))
		return(FALSE);
	memcpy(p, kat_R, n);
	rng_used++;
	return(TRUE);
}

static int kat_run(int exact) {
	uint8_t priv[MP_CRYPTO_MAYO_PRIV];
	uint8_t pub[MP_CRYPTO_MAYO_PK_SIZE];
	uint8_t sig[MP_CRYPTO_MAYO_SIG_SIZE];
	uint8_t priv2[MP_CRYPTO_MAYO_PRIV];
	uint8_t badseed[MP_CRYPTO_MAYO_SK_SIZE];
	uint8_t before[MP_CRYPTO_MAYO_PRIV];

	memset(priv, 0xa5, sizeof(priv));
	memset(pub, 0xa5, sizeof(pub));
	if(mp_crypto_mayo_keypair(kat_sk, MP_CRYPTO_MAYO_SK_SIZE - 1u, priv, pub) != FALSE)
		return(1);
	if(priv[0] != 0xa5 || pub[0] != 0xa5)
		return(1);
	if(mp_crypto_mayo_keypair(kat_sk, MP_CRYPTO_MAYO_SK_SIZE, priv, pub) != TRUE)
		return(1);
	if(memcmp(pub, kat_pk, sizeof(kat_pk)))
		return(1);
	rng_used = 0;
	if(mp_crypto_mayo_sign(priv, kat_msg, KAT_MSG_LEN, sig) != MP_CRYPTO_MAYO_SIG_SIZE)
		return(1);
	if(exact && memcmp(sig, kat_sig, sizeof(kat_sig)))
		return(1);
	if(mp_crypto_mayo_verify(pub, kat_msg, KAT_MSG_LEN, sig, sizeof(sig)) != YES)
		return(1);
	if(mp_crypto_mayo_verify(pub, kat_msg, KAT_MSG_LEN, kat_sig, sizeof(kat_sig)) != YES)
		return(1);
	sig[0] ^= 1;
	if(mp_crypto_mayo_verify(pub, kat_msg, KAT_MSG_LEN, sig, sizeof(sig)) != NO)
		return(1);
	memcpy(before, priv, sizeof(before));
	rng_used = 0;
	if(mp_crypto_mayo_sign_to(priv, priv2, kat_msg, KAT_MSG_LEN, sig) != MP_CRYPTO_MAYO_SIG_SIZE)
		return(1);
	if(memcmp(before, priv, sizeof(before)))
		return(1);
	if(mp_crypto_mayo_verify(pub, kat_msg, KAT_MSG_LEN, sig, sizeof(sig)) != YES)
		return(1);
	memset(sig, 0x5a, sizeof(sig));
	rng_fail = 1;
	if(mp_crypto_mayo_sign(priv, kat_msg, KAT_MSG_LEN, sig) != 0)
		return(1);
	if(sig[0] != 0x5a)
		return(1);
	rng_fail = 0;
#ifdef MP_CRYPTO_SCA
	memset(priv, 0xa5, sizeof(priv));
	memset(pub, 0xa5, sizeof(pub));
	test_mask_entropy_fail = 1;
	if(mp_crypto_mayo_keypair(kat_sk, MP_CRYPTO_MAYO_SK_SIZE, priv, pub) != FALSE)
		return(1);
	if(priv[0] != 0xa5 || pub[0] != 0xa5)
		return(1);
	test_mask_entropy_fail = 0;
	if(mp_crypto_mayo_keypair(kat_sk, MP_CRYPTO_MAYO_SK_SIZE, priv, pub) != TRUE)
		return(1);
	memset(sig, 0x5a, sizeof(sig));
	test_mask_entropy_fail = 1;
	if(mp_crypto_mayo_sign(priv, kat_msg, KAT_MSG_LEN, sig) != 0)
		return(1);
	if(sig[0] != 0x5a)
		return(1);
	test_mask_entropy_fail = 0;
#endif
	(void)badseed;
	return(0);
}
