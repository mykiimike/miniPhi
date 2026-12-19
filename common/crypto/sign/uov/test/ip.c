/* Host vectors. Not linked into the firmware. uov-Ip, specification 2.0.
 * official.inc is NIST KAT count 0 for OV(256,112,44)-pkc-skc: the 32-byte
 * secret seed, the public key and the signature. kat.inc is the deterministic
 * signature of the seed below, salt SHAKE-256(seed || message), first 16 bytes.
 */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_UOV
#define MP_CRYPTO_UOV_SET Ip
#define MP_CRYPTO_UOV_DETERMINISTIC
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/ct.h>
#include <crypto/uov.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../ct/ct.c"
#include "../../../hash/shake/shake.c"
#include "../../../lock/lock.c"
#include "../uov.c"
#include "kat.inc"
#include "official.inc"

static const uint8_t msg[8] = { 'u', 'o', 'v', 't', 'e', 's', 't', 0 };

static void fill_seed(uint8_t seed[32]) {
	unsigned int i;

	for(i = 0; i < 32; i++)
		seed[i] = (uint8_t)(i * 3u + 1u);
}

int main(void) {
	uint8_t seed[32];
	uint8_t priv[MP_CRYPTO_UOV_PRIV];
	uint8_t priv2[MP_CRYPTO_UOV_PRIV];
	uint8_t pub[MP_CRYPTO_UOV_PK];
	uint8_t sig[MP_CRYPTO_UOV_SIG];
	uint8_t bad[MP_CRYPTO_UOV_SIG];
	uint8_t mark_priv[MP_CRYPTO_UOV_PRIV];
	uint8_t mark_pub[16];

	fill_seed(seed);
	memset(priv, 0xa5, sizeof(priv));
	memset(pub, 0xa5, 16);
	memcpy(mark_priv, priv, sizeof(priv));
	memcpy(mark_pub, pub, 16);
	if(mp_crypto_uov_keypair(seed, 31, priv, pub) != FALSE) {
		fprintf(stderr, "short seed accepted\n");
		return(1);
	}
	if(memcmp(priv, mark_priv, sizeof(priv)) != 0 || memcmp(pub, mark_pub, 16) != 0) {
		fprintf(stderr, "short seed wrote a key\n");
		return(1);
	}
#ifdef MP_CRYPTO_SCA
	test_mask_entropy_fail = 1;
	if(mp_crypto_uov_keypair(seed, 32, priv, pub) != FALSE) {
		fprintf(stderr, "keygen ran without mask entropy\n");
		return(1);
	}
	if(memcmp(priv, mark_priv, sizeof(priv)) != 0 || memcmp(pub, mark_pub, 16) != 0) {
		fprintf(stderr, "failed keygen wrote a key\n");
		return(1);
	}
	test_mask_entropy_fail = 0;
#endif
	if(mp_crypto_uov_keypair(seed, 32, priv, pub) != TRUE) {
		fprintf(stderr, "keypair failed\n");
		return(1);
	}
	if(memcmp(pub, uov_kat_pk, MP_CRYPTO_UOV_PK) != 0) {
		fprintf(stderr, "public key differs from the reference\n");
		return(1);
	}
	if(mp_crypto_uov_verify(uov_kat_pk, msg, sizeof(msg), uov_kat_sig, MP_CRYPTO_UOV_SIG) != YES) {
		fprintf(stderr, "reference signature rejected\n");
		return(1);
	}
	if(mp_crypto_uov_keypair(uov_off_sk, 32, priv, pub) != TRUE) {
		fprintf(stderr, "official keypair failed\n");
		return(1);
	}
	if(memcmp(pub, uov_off_pk, MP_CRYPTO_UOV_PK) != 0) {
		fprintf(stderr, "official public key differs\n");
		return(1);
	}
	if(mp_crypto_uov_verify(uov_off_pk, uov_off_msg, sizeof(uov_off_msg), uov_off_sig, MP_CRYPTO_UOV_SIG) != YES) {
		fprintf(stderr, "official signature rejected\n");
		return(1);
	}
	if(mp_crypto_uov_keypair(seed, 32, priv, pub) != TRUE) {
		fprintf(stderr, "keypair failed\n");
		return(1);
	}
	memset(sig, 0xa5, sizeof(sig));
#ifdef MP_CRYPTO_SCA
	test_mask_entropy_fail = 1;
	if(mp_crypto_uov_sign(priv, msg, sizeof(msg), sig) != 0) {
		fprintf(stderr, "sign ran without mask entropy\n");
		return(1);
	}
	if(sig[0] != 0xa5) {
		fprintf(stderr, "failed sign wrote a signature\n");
		return(1);
	}
	test_mask_entropy_fail = 0;
#endif
	if(mp_crypto_uov_sign(priv, msg, sizeof(msg), sig) != MP_CRYPTO_UOV_SIG) {
		fprintf(stderr, "sign failed\n");
		return(1);
	}
	if(memcmp(sig, uov_kat_sig, MP_CRYPTO_UOV_SIG) != 0) {
		fprintf(stderr, "signature differs from the reference\n");
		return(1);
	}
	if(mp_crypto_uov_verify(pub, msg, sizeof(msg), sig, MP_CRYPTO_UOV_SIG) != YES) {
		fprintf(stderr, "verify failed\n");
		return(1);
	}
	memcpy(bad, sig, sizeof(bad));
	bad[0] ^= 1u;
	if(mp_crypto_uov_verify(pub, msg, sizeof(msg), bad, MP_CRYPTO_UOV_SIG) != NO) {
		fprintf(stderr, "flipped signature accepted\n");
		return(1);
	}
	memcpy(priv2, priv, sizeof(priv));
	memset(sig, 0, sizeof(sig));
	if(mp_crypto_uov_sign_to(priv, priv2, msg, sizeof(msg), sig) != MP_CRYPTO_UOV_SIG) {
		fprintf(stderr, "sign_to failed\n");
		return(1);
	}
	if(memcmp(sig, uov_kat_sig, MP_CRYPTO_UOV_SIG) != 0) {
		fprintf(stderr, "sign_to signature differs\n");
		return(1);
	}
	if(mp_crypto_uov_sign_to(priv, sig, msg, sizeof(msg), sig) != 0) {
		fprintf(stderr, "overlapping sign_to accepted\n");
		return(1);
	}
	printf("uov-Ip kat ok\n");
	return(0);
}
