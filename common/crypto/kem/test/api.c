/* Host check of the KEM index. Not linked into the firmware.
 * mp_crypto_kem_decaps_to() leaves priv untouched and writes priv_out.
 * mp_crypto_kem_encaps_rng() draws the X25519 coins itself. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_KDF_HKDF
#define SUPPORT_COMMON_CRYPTO_KEM
#define SUPPORT_COMMON_CRYPTO_KEM_X25519
#define SUPPORT_COMMON_CRYPTO_ECC_MONTGOMERY_CURVE25519
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_RNG
#include <mp.h>
#include <crypto/ct.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/hkdf.h>
#include <crypto/x25519.h>
#include <crypto/kem.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

static int rng_fail;
static unsigned int rng_calls;

mp_ret_t mp_crypto_rng_bytes(void *out, unsigned int size) {
	uint8_t *p = out;
	unsigned int i;

	rng_calls++;
	if(rng_fail || !out)
		return(FALSE);
	for(i = 0; i < size; i++)
		p[i] = (uint8_t)(rng_calls * 31u + i * 17u + 3u);
	return(TRUE);
}

#include "../../ct/ct.c"
#include "../../hash/sha256/sha256.c"
#include "../../hash/index.c"
#include "../../mac/hmac/hmac.c"
#include "../../kdf/hkdf/hkdf.c"
#include "../dhkem.c"
#include "../../ecc/montgomery/curve25519/curve25519.c"
#include "../dhkem/x25519/x25519.c"
#include "../index.c"

int main(void) {
	uint8_t seed[32], coins[32];
	uint8_t priv[MP_CRYPTO_X25519_PRIV], keep[MP_CRYPTO_X25519_PRIV], out[MP_CRYPTO_X25519_PRIV + 4];
	uint8_t pub[MP_CRYPTO_X25519_PUB], ct[MP_CRYPTO_X25519_CT];
	uint8_t ss[MP_CRYPTO_X25519_SS], back[MP_CRYPTO_X25519_SS];
	unsigned int i;

	for(i = 0; i < sizeof(seed); i++) {
		seed[i] = (uint8_t)(i * 7u + 1u);
		coins[i] = (uint8_t)(i * 13u + 5u);
	}
	if(mp_crypto_kem_keypair("X25519", seed, sizeof(seed), priv, sizeof(priv), pub, sizeof(pub)) != TRUE)
		return(host_fail("keypair"));
	if(mp_crypto_kem_encaps("X25519", pub, sizeof(pub), coins, sizeof(coins), ss, sizeof(ss), ct, sizeof(ct)) != sizeof(ct))
		return(host_fail("encaps"));
	memcpy(keep, priv, sizeof(priv));
	memset(out, 0xa5, sizeof(out));
	if(mp_crypto_kem_decaps_to("X25519", priv, sizeof(priv), out, sizeof(out), ct, sizeof(ct), back, sizeof(back)) != YES)
		return(host_fail("decaps_to"));
	if(memcmp(back, ss, sizeof(ss)) != 0)
		return(host_fail("decaps_to secret"));
	if(memcmp(priv, keep, sizeof(priv)) != 0)
		return(host_fail("decaps_to wrote priv"));
	if(out[MP_CRYPTO_X25519_PRIV] != 0xa5)
		return(host_fail("decaps_to wrote past privSize"));
	memset(back, 0, sizeof(back));
	if(mp_crypto_kem_decaps("X25519", out, MP_CRYPTO_X25519_PRIV, ct, sizeof(ct), back, sizeof(back)) != YES || memcmp(back, ss, sizeof(ss)) != 0)
		return(host_fail("priv_out is not a key"));
	if(mp_crypto_kem_decaps_to("X25519", priv, sizeof(priv), out, MP_CRYPTO_X25519_PRIV - 1, ct, sizeof(ct), back, sizeof(back)) != NO)
		return(host_fail("short priv_out"));
	if(mp_crypto_kem_decaps_to("X25519", priv, sizeof(priv), priv, sizeof(priv), ct, sizeof(ct), back, sizeof(back)) != NO)
		return(host_fail("overlap"));
	if(mp_crypto_kem_decaps_to("nope", priv, sizeof(priv), out, sizeof(out), ct, sizeof(ct), back, sizeof(back)) != NO)
		return(host_fail("unknown name"));
	memset(ct, 0x5a, sizeof(ct));
	memset(ss, 0x5a, sizeof(ss));
	if(mp_crypto_kem_encaps_rng("x25519", pub, sizeof(pub), ss, sizeof(ss), ct, sizeof(ct)) != sizeof(ct) || rng_calls != 1)
		return(host_fail("encaps_rng"));
	if(mp_crypto_kem_decaps("X25519", priv, sizeof(priv), ct, sizeof(ct), back, sizeof(back)) != YES || memcmp(back, ss, sizeof(ss)) != 0)
		return(host_fail("encaps_rng secret"));
	rng_fail = 1;
	memset(ct, 0x5a, sizeof(ct));
	memset(ss, 0x5a, sizeof(ss));
	if(mp_crypto_kem_encaps_rng("X25519", pub, sizeof(pub), ss, sizeof(ss), ct, sizeof(ct)) != 0)
		return(host_fail("encaps_rng without entropy"));
	for(i = 0; i < sizeof(ct); i++)
		if(ct[i] != 0x5a)
			return(host_fail("encaps_rng wrote ct"));
	for(i = 0; i < sizeof(ss); i++)
		if(ss[i] != 0x5a)
			return(host_fail("encaps_rng wrote ss"));
	rng_fail = 0;
	if(mp_crypto_kem_encaps_rng("nope", pub, sizeof(pub), ss, sizeof(ss), ct, sizeof(ct)) != 0)
		return(host_fail("encaps_rng unknown name"));
	printf("kem api ok\n");
	return(0);
}
