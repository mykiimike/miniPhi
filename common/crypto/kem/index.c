/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * miniPhi - RTOS                                                          *
 * Copyright (C) 2026  Michael VERGOZ                                      *
 *                                                                         *
 * This program is free software; you can redistribute it and/or modify    *
 * it under the terms of the GNU General Public License as published by    *
 * the Free Software Foundation; either version 3 of the License, or       *
 * (at your option) any later version.                                     *
 *                                                                         *
 * This program is distributed in the hope that it will be useful,         *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of          *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the           *
 * GNU General Public License for more details.                            *
 *                                                                         *
 * You should have received a copy of the GNU General Public License       *
 * along with this program; if not, write to the Free Software Foundation, *
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301  USA       *
 *                                                                         *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#include <mp.h>

#ifdef SUPPORT_COMMON_CRYPTO_KEM

/**
@defgroup mpCommonKem KEM API

@ingroup mpCommon

@brief Any key encapsulation of the build, picked by name

@code
uint8_t priv[MP_CRYPTO_KEM_PRIV_MAX];
uint8_t pub[MP_CRYPTO_KEM_PUB_MAX];
uint8_t ct[MP_CRYPTO_KEM_CT_MAX];
uint8_t ss[MP_CRYPTO_KEM_SS_MAX];
uint8_t back[MP_CRYPTO_KEM_SS_MAX];
unsigned int n;

if(mp_crypto_kem_keypair("MLKEM", seed, 64, priv, sizeof(priv), pub, sizeof(pub)) == TRUE) {
	n = mp_crypto_kem_encaps("MLKEM", pub, MP_CRYPTO_MLKEM_PUB, coins, 32, ss, sizeof(ss), ct, sizeof(ct));
	if(n && mp_crypto_kem_decaps("MLKEM", priv, MP_CRYPTO_MLKEM_PRIV, ct, n, back, sizeof(back)) == YES)
		;
}
@endcode

The caller owns every buffer and passes its size. A key or ciphertext going
in has exactly the algorithm's length; a buffer coming out is at least that
large, so the _MAX buffers fit every algorithm. One algorithm keeps its own scratch, so one
encapsulation runs at a time. A new algorithm needs one line in the table
below and mp_crypto_<algo>_decaps_fuse().

@{
*/

#define _MP_CRYPTO_KEM_ENTRY(id, name, label, priv, pub, ct, ss, seed, coins, encaps_rng) \
	{ name, label, priv, pub, ct, ss, seed, coins, \
	  mp_crypto_##id##_keypair, mp_crypto_##id##_encaps, mp_crypto_##id##_decaps, mp_crypto_##id##_decaps_fuse, encaps_rng }

static const mp_crypto_kem_algo_t _mp_crypto_kem_algos[] = {
#ifdef SUPPORT_COMMON_CRYPTO_KEM_MLKEM
	_MP_CRYPTO_KEM_ENTRY(mlkem, "MLKEM", "ML-KEM", MP_CRYPTO_MLKEM_PRIV, MP_CRYPTO_MLKEM_PUB, MP_CRYPTO_MLKEM_CT, MP_CRYPTO_MLKEM_SS, MP_CRYPTO_MLKEM_SEED, MP_CRYPTO_MLKEM_COINS, mp_crypto_mlkem_encaps_rng),
#endif
#ifdef SUPPORT_COMMON_CRYPTO_KEM_FRODO
	_MP_CRYPTO_KEM_ENTRY(frodo, "FRODO", "FrodoKEM", MP_CRYPTO_FRODO_PRIV, MP_CRYPTO_FRODO_PUB, MP_CRYPTO_FRODO_CT, MP_CRYPTO_FRODO_SS, MP_CRYPTO_FRODO_SEED, MP_CRYPTO_FRODO_COINS, mp_crypto_frodo_encaps_rng),
#endif
#ifdef SUPPORT_COMMON_CRYPTO_KEM_HQC
	_MP_CRYPTO_KEM_ENTRY(hqc, "HQC", MP_CRYPTO_HQC_LABEL, MP_CRYPTO_HQC_PRIV, MP_CRYPTO_HQC_PUB, MP_CRYPTO_HQC_CT, MP_CRYPTO_HQC_SS, MP_CRYPTO_HQC_SEED, MP_CRYPTO_HQC_COINS, mp_crypto_hqc_encaps_rng),
#endif
#ifdef SUPPORT_COMMON_CRYPTO_KEM_X25519
	_MP_CRYPTO_KEM_ENTRY(x25519, "X25519", "X25519", MP_CRYPTO_X25519_PRIV, MP_CRYPTO_X25519_PUB, MP_CRYPTO_X25519_CT, MP_CRYPTO_X25519_SS, MP_CRYPTO_X25519_SEED, MP_CRYPTO_X25519_COINS, NULL),
#endif
#ifdef SUPPORT_COMMON_CRYPTO_KEM_X448
	_MP_CRYPTO_KEM_ENTRY(x448, "X448", "X448", MP_CRYPTO_X448_PRIV, MP_CRYPTO_X448_PUB, MP_CRYPTO_X448_CT, MP_CRYPTO_X448_SS, MP_CRYPTO_X448_SEED, MP_CRYPTO_X448_COINS, NULL),
#endif
#ifdef SUPPORT_COMMON_CRYPTO_KEM_RSAKEM
	_MP_CRYPTO_KEM_ENTRY(rsakem, "RSAKEM", "RSA-KEM", MP_CRYPTO_RSAKEM_PRIV, MP_CRYPTO_RSAKEM_PUB, MP_CRYPTO_RSAKEM_CT, MP_CRYPTO_RSAKEM_SS, MP_CRYPTO_RSAKEM_SEED, MP_CRYPTO_RSAKEM_COINS, NULL),
#endif
#ifdef SUPPORT_COMMON_CRYPTO_KEM_P256
	_MP_CRYPTO_KEM_ENTRY(p256, "P256", "P-256", MP_CRYPTO_P256_PRIV, MP_CRYPTO_P256_PUB, MP_CRYPTO_P256_CT, MP_CRYPTO_P256_SS, MP_CRYPTO_P256_SEED, MP_CRYPTO_P256_COINS, NULL),
#endif
	{ NULL, NULL, 0, 0, 0, 0, 0, 0, NULL, NULL, NULL, NULL, NULL },
};

#define _MP_CRYPTO_KEM_COUNT ((int)(sizeof(_mp_crypto_kem_algos) / sizeof(_mp_crypto_kem_algos[0])) - 1)

static int _mp_crypto_kem_same(const char *a, const char *b) {
	char x, y;

	while(*a && *b) {
		x = *a++;
		y = *b++;
		if(x >= 'a' && x <= 'z')
			x -= 'a' - 'A';
		if(y >= 'a' && y <= 'z')
			y -= 'a' - 'A';
		if(x != y)
			return(0);
	}
	return(*a == *b);
}

/**
 * @brief Number of algorithms in the build
 * @return The count
 */
int mp_crypto_kem_count(void) {
	return(_MP_CRYPTO_KEM_COUNT);
}

/**
 * @brief Algorithm at index, NULL past the end
 * @param[in] index From 0 to mp_crypto_kem_count() - 1
 * @return The algorithm, or NULL
 */
const mp_crypto_kem_algo_t *mp_crypto_kem_at(int index) {
	if(index < 0 || index >= _MP_CRYPTO_KEM_COUNT)
		return(NULL);
	return(&_mp_crypto_kem_algos[index]);
}

/**
 * @brief Algorithm by name
 * @param[in] name Module name or label, any case
 * @return NULL when the build does not carry it
 */
const mp_crypto_kem_algo_t *mp_crypto_kem_find(const char *name) {
	int n;

	if(!name)
		return(NULL);
	for(n = 0; n < _MP_CRYPTO_KEM_COUNT; n++) {
		if(_mp_crypto_kem_same(name, _mp_crypto_kem_algos[n].name) || _mp_crypto_kem_same(name, _mp_crypto_kem_algos[n].label))
			return(&_mp_crypto_kem_algos[n]);
	}
	return(NULL);
}

/**
 * @brief Build a key pair
 * @param[in] name Module name or label, any case
 * @param[in] seed Entropy; each algorithm says how many bytes it needs
 * @param[in] seedlen Length of seed
 * @param[out] priv The private key
 * @param[in] privsize Bytes available at priv, at least the algorithm's privSize
 * @param[out] pub The public key
 * @param[in] pubsize Bytes available at pub, at least the algorithm's pubSize
 * @return FALSE when name is unknown, the seed is too short or a buffer is too small
 */
mp_ret_t mp_crypto_kem_keypair(const char *name, const void *seed, unsigned int seedlen, void *priv, unsigned int privsize, void *pub, unsigned int pubsize) {
	const mp_crypto_kem_algo_t *algo = mp_crypto_kem_find(name);

	if(!algo)
		return(FALSE);
	return(algo->keypair(seed, seedlen, priv, privsize, pub, pubsize));
}

/**
 * @brief Encapsulate
 * @param[in] name Module name or label, any case
 * @param[in] pub The public key
 * @param[in] publen Length of pub, exactly the algorithm's pubSize
 * @param[in] coins Explicit randomness
 * @param[in] coinslen Length of coins
 * @param[out] ss The shared secret, ssSize bytes
 * @param[in] sssize Bytes available at ss, at least ssSize
 * @param[out] ct The ciphertext, ctSize bytes
 * @param[in] ctsize Bytes available at ct, at least ctSize
 * @return Bytes written into ct, or 0
 */
unsigned int mp_crypto_kem_encaps(const char *name, const void *pub, unsigned int publen, const void *coins, unsigned int coinslen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize) {
	const mp_crypto_kem_algo_t *algo = mp_crypto_kem_find(name);

	if(!algo)
		return(0);
	return(algo->encaps(pub, publen, coins, coinslen, ss, sssize, ct, ctsize));
}

/**
 * @brief Encapsulate with coins drawn from the RNG
 *
 * ML-KEM, FrodoKEM and HQC draw their own coins; with MP_CRYPTO_SCA and
 * MP_CRYPTO_SCA_ENCAPS those stay in shares. The others get coinsSize bytes
 * from mp_crypto_rng_bytes(), wiped after the call.
 *
 * @param[in] name Module name or label, any case
 * @param[in] pub The public key
 * @param[in] publen Length of pub, exactly the algorithm's pubSize
 * @param[out] ss The shared secret, ssSize bytes
 * @param[in] sssize Bytes available at ss, at least ssSize
 * @param[out] ct The ciphertext, ctSize bytes
 * @param[in] ctsize Bytes available at ct, at least ctSize
 * @return Bytes written into ct, or 0 when name is unknown, a size is wrong or the draw fails
 */
unsigned int mp_crypto_kem_encaps_rng(const char *name, const void *pub, unsigned int publen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize) {
	const mp_crypto_kem_algo_t *algo = mp_crypto_kem_find(name);
#ifdef SUPPORT_COMMON_CRYPTO_RNG
	uint8_t coins[MP_CRYPTO_KEM_COINS_MAX];
	unsigned int n;
#endif

	if(!algo)
		return(0);
	if(algo->encaps_rng)
		return(algo->encaps_rng(pub, publen, ss, sssize, ct, ctsize));
#ifdef SUPPORT_COMMON_CRYPTO_RNG
	n = 0;
	if(algo->coinsSize <= sizeof(coins) && mp_crypto_rng_bytes(coins, algo->coinsSize) == TRUE)
		n = algo->encaps(pub, publen, coins, algo->coinsSize, ss, sssize, ct, ctsize);
	mp_crypto_wipe(coins, sizeof(coins));
	return(n);
#else
	(void)pub;
	(void)publen;
	(void)ss;
	(void)sssize;
	(void)ct;
	(void)ctsize;
	return(0);
#endif
}

/**
 * @brief Decapsulate
 * @param[in] name Module name or label, any case
 * @param[in] priv The private key
 * @param[in] privlen Length of priv, exactly the algorithm's privSize
 * @param[in] ct The ciphertext
 * @param[in] ctlen Length of ct
 * @param[out] ss The shared secret, ssSize bytes
 * @param[in] sssize Bytes available at ss, at least ssSize
 * @return YES when the lengths are right. NO when the name is unknown or a length is not.
 */
mp_bool_t mp_crypto_kem_decaps(const char *name, void *priv, unsigned int privlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	const mp_crypto_kem_algo_t *algo = mp_crypto_kem_find(name);

	if(!algo)
		return(NO);
	return(algo->decaps(priv, privlen, ct, ctlen, ss, sssize));
}

/**
 * @brief Decapsulate into a second key slot
 *
 * priv is copied to priv_out and the decapsulation runs on priv_out, so a
 * masked key refreshes there and priv is never written. A caller keeping
 * two persistent slots switches to priv_out only after YES.
 *
 * @param[in] name Module name or label, any case
 * @param[in] priv The private key, read only
 * @param[in] privlen Length of priv, exactly the algorithm's privSize
 * @param[out] priv_out The key after the call, must not overlap priv
 * @param[in] privoutsize Bytes available at priv_out, at least privSize
 * @param[in] ct The ciphertext
 * @param[in] ctlen Length of ct
 * @param[out] ss The shared secret, ssSize bytes
 * @param[in] sssize Bytes available at ss, at least ssSize
 * @return As mp_crypto_kem_decaps(). NO, with nothing written, when priv_out is short or overlaps priv.
 */
mp_bool_t mp_crypto_kem_decaps_to(const char *name, const void *priv, unsigned int privlen, void *priv_out, unsigned int privoutsize, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	const mp_crypto_kem_algo_t *algo = mp_crypto_kem_find(name);
	const uint8_t *a = priv;
	uint8_t *b = priv_out;

	if(!algo || !a || !b || privlen != algo->privSize || privoutsize < algo->privSize)
		return(NO);
	if(a < b + privlen && b < a + privlen)
		return(NO);
	memcpy(b, a, privlen);
	return(algo->decaps(b, privlen, ct, ctlen, ss, sssize));
}

/**
 * @brief Decapsulate with a fuse slot
 * @param[in] name Module name or label, any case
 * @param[in] fuse Slot the algorithm names
 * @param[in] wrapped That algorithm's wrapped key
 * @param[in] wrappedlen Byte length of wrapped
 * @param[in] ct The ciphertext
 * @param[in] ctlen Length of ct
 * @param[out] ss The shared secret
 * @param[in] sssize Bytes available at ss, at least ssSize
 * @return YES when the accelerator wrote ss. NO when it has no such path.
 */
mp_bool_t mp_crypto_kem_decaps_fuse(const char *name, const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	const mp_crypto_kem_algo_t *algo = mp_crypto_kem_find(name);

	if(!algo || !algo->decaps_fuse)
		return(NO);
	return(algo->decaps_fuse(fuse, wrapped, wrappedlen, ct, ctlen, ss, sssize));
}

/**@}*/

#endif
