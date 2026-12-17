/* cttaint-sca */
/* DHKEM P-256. The private key is secret through decaps. The ciphertext is public.
 * The shared secret stays secret. */

#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_KDF_HKDF
#define SUPPORT_COMMON_CRYPTO_KEM
#define SUPPORT_COMMON_CRYPTO_KEM_P256
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/hkdf.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/weierstrass.h>
#include <crypto/p256.h>
#include <crypto/kem.h>
#include "harness.h"

#define _sha256_k _phi_sha256_k
#define _sha256_iv _phi_sha256_iv
#define _sha256_block _phi_sha256_block
#include "../../crypto/hash/sha256/sha256.c"
#undef _sha256_k
#undef _sha256_iv
#undef _sha256_block
#include "../../crypto/hash/index.c"
#include "../../crypto/mac/hmac/hmac.c"
#include "../../crypto/kdf/hkdf/hkdf.c"
#include "../../crypto/lock/lock.c"
#define _wide _bn_wide
#include "../../crypto/bn/bn.c"
#undef _wide
#include "../../crypto/ecc/weierstrass/weierstrass.c"
#include "../../crypto/kem/dhkem.c"
#include "../../crypto/kem/dhkem/p256/p256.c"

int main(void) {
	static const uint8_t ikmR[32] = {
		0x66, 0x8b, 0x37, 0x17, 0x1f, 0x10, 0x72, 0xf3, 0xcf, 0x12, 0xea, 0x8a, 0x23, 0x6a, 0x45, 0xdf,
		0x23, 0xfc, 0x13, 0xb8, 0x2a, 0xf3, 0x60, 0x9a, 0xd1, 0xe3, 0x54, 0xf6, 0xef, 0x81, 0x75, 0x50,
	};
	static const uint8_t ikmE[32] = {
		0x42, 0x70, 0xe5, 0x4f, 0xfd, 0x08, 0xd7, 0x9d, 0x59, 0x28, 0x02, 0x0a, 0xf4, 0x68, 0x6d, 0x8f,
		0x6b, 0x7d, 0x35, 0xdb, 0xe4, 0x70, 0x26, 0x5f, 0x1f, 0x5a, 0xa2, 0x28, 0x16, 0xce, 0x86, 0x0e,
	};
	uint8_t priv[32], pub[65], ss[32], ct[65], back[32];

	if(mp_crypto_p256_keypair(ikmR, 32, priv, 32, pub, 65) != TRUE)
		return(1);
	if(mp_crypto_p256_encaps(pub, 65, ikmE, 32, ss, 32, ct, 65) != 65)
		return(1);
	ct_public(ct, sizeof(ct));
	ct_set(back, sizeof(back), 0);
	ct_poison(priv, sizeof(priv));
	mp_crypto_p256_decaps(priv, 32, ct, 65, back, 32);
	ct_use(back, sizeof(back));
	return(0);
}
