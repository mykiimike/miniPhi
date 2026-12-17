/* cttaint-sca */
/* X448 ladder. The scalar is secret. The u-coordinate (base point 5) is public.
 * The shared secret stays secret. */

#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_KDF_HKDF
#define SUPPORT_COMMON_CRYPTO_KEM
#define SUPPORT_COMMON_CRYPTO_KEM_X448
#define SUPPORT_COMMON_CRYPTO_ECC_MONTGOMERY_CURVE448
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/sha512.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/hkdf.h>
#include <crypto/x448.h>
#include <crypto/kem.h>
#include "harness.h"

#define _sha512_k _phi_sha512_k
#define _sha512_iv _phi_sha512_iv
#include "../../crypto/hash/sha512/sha512.c"
#undef _sha512_k
#undef _sha512_iv
#include "../../crypto/hash/index.c"
#include "../../crypto/mac/hmac/hmac.c"
#include "../../crypto/kdf/hkdf/hkdf.c"
#include "../../crypto/kem/dhkem.c"
#include "../../crypto/ecc/montgomery/curve448/curve448.c"
#include "../../crypto/kem/dhkem/x448/x448.c"

int main(void) {
	uint8_t scalar[56], point[56], out[56];

	ct_set(scalar, sizeof(scalar), 0x42);
	memset(point, 0, sizeof(point));
	point[0] = 5;
	ct_public(point, sizeof(point));
	ct_set(out, sizeof(out), 0);
	ct_poison(scalar, sizeof(scalar));
	mp_crypto_x448(out, scalar, point);
	ct_use(out, sizeof(out));
	return(0);
}
