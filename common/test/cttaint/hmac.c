/* cttaint-sca */
/* HMAC-SHA-256 and HMAC-SHA-512. The key is secret. The message is public.
 * The tag is a published MAC, unpoisoned only after the call. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/sha512.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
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

static void mac(const char *hash, unsigned int taglen) {
	uint8_t key[32], tag[64];
	static const uint8_t msg[16] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };

	ct_set(key, sizeof(key), 0x42);
	ct_set(tag, sizeof(tag), 0);
	ct_poison(key, sizeof(key));
	ct_sink_byte = (uint8_t)mp_crypto_hmac(hash, key, sizeof(key), msg, sizeof(msg), tag);
	ct_public(tag, taglen);
	ct_use(tag, taglen);
}

int main(void) {
	mac("SHA256", 32);
	mac("SHA512", 64);
	return(0);
}
