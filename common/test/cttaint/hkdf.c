/* cttaint-sca */
/* HKDF-SHA-256 and HKDF-SHA-512. The IKM is secret. Salt and info are public.
 * The OKM stays secret (it is keying material), so it is not unpoisoned. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_KDF_HKDF
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/sha512.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/hkdf.h>
#include "harness.h"

#define _sha256_k _phi_sha256_k
#define _sha256_iv _phi_sha256_iv
#define _sha256_block _phi_sha256_block
#include "../../crypto/hash/sha256/sha256.c"
#undef _sha256_k
#undef _sha256_iv
#undef _sha256_block
#undef ROR
#define _sha512_k _phi_sha512_k
#define _sha512_iv _phi_sha512_iv
#include "../../crypto/hash/sha512/sha512.c"
#undef _sha512_k
#undef _sha512_iv
#undef ROR
#include "../../crypto/hash/index.c"
#include "../../crypto/mac/hmac/hmac.c"
#include "../../crypto/kdf/hkdf/hkdf.c"

static void expand(const char *hash) {
	uint8_t ikm[32], okm[32];
	static const uint8_t salt[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
	static const uint8_t info[4] = { 'i', 'n', 'f', 'o' };

	ct_set(ikm, sizeof(ikm), 0x51);
	ct_set(okm, sizeof(okm), 0);
	ct_poison(ikm, sizeof(ikm));
	ct_sink_byte = (uint8_t)mp_crypto_hkdf(hash, salt, sizeof(salt), ikm, sizeof(ikm), info, sizeof(info), okm, sizeof(okm));
	ct_use(okm, sizeof(okm));
}

int main(void) {
	expand("SHA256");
	expand("SHA512");
	return(0);
}
