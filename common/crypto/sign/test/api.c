/* Host check of the signature index. Not linked into the firmware.
 * mp_crypto_sign_to() leaves priv untouched and writes priv_out. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN
#define SUPPORT_COMMON_CRYPTO_SIGN_ED25519
#define SUPPORT_COMMON_CRYPTO_ECC_EDWARDS_ED25519
#include <mp.h>
#include <crypto/sha512.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/ed25519.h>
#include <crypto/sign.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../ct/ct.c"
/* sha2.c, pulled in by the host mp.h under MP_CRYPTO_SCA, uses the same static names. */
#define _sha512_k _phi_sha512_k
#define _sha512_iv _phi_sha512_iv
#include "../../hash/sha512/sha512.c"
#undef _sha512_k
#undef _sha512_iv
#include "../../lock/lock.c"
#define _wide _bn_wide
#include "../../bn/bn.c"
#undef _wide
#include "../../ecc/edwards/ed25519/ed25519.c"
#include "../eddsa/ed25519/ed25519.c"
#include "../index.c"

int main(void) {
	static const char msg[] = "sign api";
	uint8_t seed[32];
	uint8_t priv[MP_CRYPTO_ED25519_PRIV], keep[MP_CRYPTO_ED25519_PRIV], out[MP_CRYPTO_ED25519_PRIV + 4];
	uint8_t both[MP_CRYPTO_ED25519_PRIV + MP_CRYPTO_ED25519_SIG];
	uint8_t pub[MP_CRYPTO_ED25519_PUB], sig[MP_CRYPTO_ED25519_SIG], again[MP_CRYPTO_ED25519_SIG];
	unsigned int i;

	for(i = 0; i < sizeof(seed); i++)
		seed[i] = (uint8_t)(i * 7u + 1u);
	if(mp_crypto_sign_keypair("ED25519", seed, sizeof(seed), priv, pub) != TRUE)
		return(host_fail("keypair"));
	memcpy(keep, priv, sizeof(priv));
	memset(out, 0xa5, sizeof(out));
	if(mp_crypto_sign_to("ed25519", priv, out, msg, sizeof(msg) - 1, sig) != MP_CRYPTO_ED25519_SIG)
		return(host_fail("sign_to"));
	if(memcmp(priv, keep, sizeof(priv)) != 0)
		return(host_fail("sign_to wrote priv"));
	if(out[MP_CRYPTO_ED25519_PRIV] != 0xa5)
		return(host_fail("sign_to wrote past privSize"));
	if(mp_crypto_sign_verify("Ed25519", pub, msg, sizeof(msg) - 1, sig, sizeof(sig)) != YES)
		return(host_fail("sign_to signature"));
	/* Under MP_CRYPTO_SCA the nonce is hedged, so only the check is stable. */
	if(mp_crypto_sign("ED25519", out, msg, sizeof(msg) - 1, again) != MP_CRYPTO_ED25519_SIG)
		return(host_fail("priv_out does not sign"));
	if(mp_crypto_sign_verify("ED25519", pub, msg, sizeof(msg) - 1, again, sizeof(again)) != YES)
		return(host_fail("priv_out is not the key"));
#ifndef MP_CRYPTO_SCA
	if(memcmp(again, sig, sizeof(sig)) != 0)
		return(host_fail("priv_out signature differs"));
#endif
	if(mp_crypto_sign_to("ED25519", priv, priv, msg, sizeof(msg) - 1, sig) != 0)
		return(host_fail("overlap priv"));
	memcpy(both, keep, sizeof(keep));
	if(mp_crypto_sign_to("ED25519", keep, both, msg, sizeof(msg) - 1, both + MP_CRYPTO_ED25519_PRIV - 1) != 0)
		return(host_fail("overlap sig"));
	if(mp_crypto_sign_to("nope", keep, out, msg, sizeof(msg) - 1, sig) != 0)
		return(host_fail("unknown name"));
	if(mp_crypto_sign_to("ED25519", NULL, out, msg, sizeof(msg) - 1, sig) != 0)
		return(host_fail("null priv"));
	printf("sign api ok\n");
	return(0);
}
