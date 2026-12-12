/* SHA-1, SHA-256, SHA-384, SHA-512 and SHAKE on a secret message. The
 * length is public. The digest is published, so it is unpoisoned only
 * after the call. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHA1
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_HASH_SHA384
#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/sha1.h>
#include <crypto/sha256.h>
#include <crypto/sha512.h>
#include <crypto/sha384.h>
#include <crypto/shake.h>
#include "harness.h"

#include "../../crypto/hash/sha1/sha1.c"
#undef ROL
#include "../../crypto/hash/sha256/sha256.c"
#undef ROR
#include "../../crypto/hash/sha512/sha512.c"
#undef ROR
#include "../../crypto/hash/sha384/sha384.c"
#include "../../crypto/hash/shake/shake.c"

static void publish(uint8_t *digest, unsigned int n) {
	ct_public(digest, n);
	ct_use(digest, n);
}

int main(void) {
	uint8_t msg[200], digest[64];

	ct_set(msg, sizeof(msg), 0x5a);
	ct_poison(msg, sizeof(msg));
	ct_set(digest, sizeof(digest), 0);
	mp_crypto_sha1(msg, sizeof(msg), digest);
	publish(digest, 20);
	ct_set(digest, sizeof(digest), 0);
	mp_crypto_sha256(msg, sizeof(msg), digest);
	publish(digest, 32);
	ct_set(digest, sizeof(digest), 0);
	mp_crypto_sha384(msg, sizeof(msg), digest);
	publish(digest, 48);
	ct_set(digest, sizeof(digest), 0);
	mp_crypto_sha512(msg, sizeof(msg), digest);
	publish(digest, 64);
	ct_set(digest, sizeof(digest), 0);
	mp_crypto_shake128(digest, 32, msg, sizeof(msg));
	publish(digest, 32);
	ct_set(digest, sizeof(digest), 0);
	mp_crypto_shake256(digest, 64, msg, sizeof(msg));
	publish(digest, 64);
	return(0);
}
