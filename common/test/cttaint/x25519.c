/* cttaint-sca */
/* X25519 ladder. The scalar is secret. The u-coordinate (base point 9) is public.
 * The shared secret stays secret. */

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
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/hkdf.h>
#include <crypto/x25519.h>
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
#include "../../crypto/kem/dhkem.c"
#include "../../crypto/ecc/montgomery/curve25519/curve25519.c"
#include "../../crypto/kem/dhkem/x25519/x25519.c"

int main(void) {
	uint8_t scalar[32], point[32], out[32];

	ct_set(scalar, sizeof(scalar), 0x42);
	memset(point, 0, sizeof(point));
	point[0] = 9;
	ct_public(point, sizeof(point));
	ct_set(out, sizeof(out), 0);
	ct_poison(scalar, sizeof(scalar));
	mp_crypto_x25519(out, scalar, point);
	ct_use(out, sizeof(out));
	return(0);
}
