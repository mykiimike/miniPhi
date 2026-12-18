/* cttaint-sca */
/* SP 800-108 counter mode HMAC-SHA-256. The KDK is secret. Label,
 * context, r and L are public. The derived key is published only
 * after the call returns. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_KDF_SP800108
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/sp800108.h>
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
#include "../../crypto/kdf/sp800108/sp800108.c"

int main(void) {
	uint8_t kdk[16], dk[40];
	static const uint8_t label[5] = { 'l', 'a', 'b', 'e', 'l' };
	static const uint8_t context[7] = { 'c', 'o', 'n', 't', 'e', 'x', 't' };

	ct_set(kdk, sizeof(kdk), 0x51);
	ct_set(dk, sizeof(dk), 0);
	ct_poison(kdk, sizeof(kdk));
	ct_sink_byte = (uint8_t)mp_crypto_sp800108("HMAC-SHA256", MP_CRYPTO_SP800108_COUNTER, 32, MP_CRYPTO_SP800108_SPEC, kdk, sizeof(kdk), label, sizeof(label), context, sizeof(context), NULL, 0, dk, sizeof(dk));
	ct_public(dk, sizeof(dk));
	ct_use(dk, sizeof(dk));
	return(0);
}
