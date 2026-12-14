/* cttaint-sca */
/* Argon2i. Password and K are secret. Salt, X and the parameters are
 * public. Addresses come from the public address block. With
 * MP_CRYPTO_SCA the derivation runs on shares and the tag is the
 * published result. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_KDF_ARGON2
#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE2
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/blake2.h>
#include <crypto/argon2.h>
#include "harness.h"

#include "../../crypto/hash/blake2/blake2b.c"
#include "../../crypto/kdf/argon2/argon2.c"

int main(void) {
	mp_crypto_argon2_param_t par;
	uint8_t password[16], salt[8], secret[8], ad[8], tag[32];
	uint8_t ws[80 * 1024];
	size_t bytes, align;

	memset(&par, 0, sizeof(par));
	par.m = 24;
	par.t = 2;
	par.p = 3;
	par.version = MP_CRYPTO_ARGON2_VERSION;
	par.type = MP_CRYPTO_ARGON2_I;
	ct_set(password, sizeof(password), 0x11);
	ct_set(salt, sizeof(salt), 0x02);
	ct_set(secret, sizeof(secret), 0x03);
	ct_set(ad, sizeof(ad), 0x04);
	ct_set(tag, sizeof(tag), 0);
	ct_set(ws, sizeof(ws), 0);
	ct_poison(password, sizeof(password));
	ct_poison(secret, sizeof(secret));
	ct_poison(ad, sizeof(ad));
	if(mp_crypto_argon2_workspace(&par, 32, &bytes, &align) != TRUE || bytes > sizeof(ws))
		return(1);
	if(mp_crypto_argon2(&par, password, sizeof(password), salt, sizeof(salt),
		secret, sizeof(secret), ad, sizeof(ad), ws, bytes, tag, 32, NULL, NULL) != TRUE)
		return(1);
	ct_public(tag, sizeof(tag));
	ct_use(tag, sizeof(tag));
	return(0);
}
