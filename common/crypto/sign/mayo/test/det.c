/* Host check of the zero randomizer. Not linked into the firmware.
 * MP_CRYPTO_MAYO_DETERMINISTIC sets R to the zero string. Two signatures
 * of one message match, and the signature verifies. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_MAYO
#define MP_CRYPTO_MAYO_DETERMINISTIC
#define MP_CRYPTO_MAYO_SET 1
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/ct.h>
#include <crypto/mayo.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../ct/ct.c"
#include "../../../hash/shake/shake.c"
#include "../../../lock/lock.c"
#include "../mayo.c"

int main(void) {
	uint8_t seed[MP_CRYPTO_MAYO_SK_SIZE];
	uint8_t priv[MP_CRYPTO_MAYO_PRIV];
	uint8_t priv2[MP_CRYPTO_MAYO_PRIV];
	uint8_t pub[MP_CRYPTO_MAYO_PK_SIZE];
	uint8_t sig[MP_CRYPTO_MAYO_SIG_SIZE];
	uint8_t sig2[MP_CRYPTO_MAYO_SIG_SIZE];
	uint8_t before[MP_CRYPTO_MAYO_PRIV];
	unsigned i;

	for(i = 0; i < sizeof(seed); i++)
		seed[i] = (uint8_t)(0x40u + i);
	if(mp_crypto_mayo_keypair(seed, sizeof(seed), priv, pub) != TRUE)
		return(1);
	if(mp_crypto_mayo_sign(priv, seed, sizeof(seed), sig) != MP_CRYPTO_MAYO_SIG_SIZE)
		return(1);
	if(mp_crypto_mayo_sign(priv, seed, sizeof(seed), sig2) != MP_CRYPTO_MAYO_SIG_SIZE)
		return(1);
	if(memcmp(sig, sig2, sizeof(sig)))
		return(1);
	if(mp_crypto_mayo_verify(pub, seed, sizeof(seed), sig, sizeof(sig)) != YES)
		return(1);
	sig[3] ^= 1;
	if(mp_crypto_mayo_verify(pub, seed, sizeof(seed), sig, sizeof(sig)) != NO)
		return(1);
	memcpy(before, priv, sizeof(before));
	if(mp_crypto_mayo_sign_to(priv, priv2, seed, sizeof(seed), sig2) != MP_CRYPTO_MAYO_SIG_SIZE)
		return(1);
	if(memcmp(before, priv, sizeof(before)))
		return(1);
	if(mp_crypto_mayo_verify(pub, seed, sizeof(seed), sig2, sizeof(sig2)) != YES)
		return(1);
	return(0);
}
