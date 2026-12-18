/* cttaint-sca */
/* scrypt. The password is secret. Salt, N, r, p and dkLen are public.
 * Under SCA, Integerify stays in shares and V is scanned in full, so
 * no secret index is declassified. The derived key is published only
 * after the call returns. */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_KDF_PBKDF2
#define SUPPORT_COMMON_CRYPTO_KDF_SCRYPT
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/pbkdf2.h>
#include <crypto/scrypt.h>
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
#include "../../crypto/kdf/pbkdf2/pbkdf2.c"
#include "../../crypto/kdf/scrypt/scrypt.c"

int main(void) {
	uint8_t password[16], dk[32], *ws;
	static const uint8_t salt[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
	size_t bytes, align;

	ct_set(password, sizeof(password), 0x51);
	ct_set(dk, sizeof(dk), 0);
	ct_poison(password, sizeof(password));
	if(mp_crypto_scrypt_workspace(16, 1, 1, &bytes, &align) != TRUE)
		return(1);
	ws = malloc(bytes);
	if(!ws)
		return(1);
	ct_set(ws, bytes, 0);
	ct_sink_byte = (uint8_t)mp_crypto_scrypt(password, sizeof(password), salt, sizeof(salt),
		16, 1, 1, ws, bytes, dk, sizeof(dk));
	ct_public(dk, sizeof(dk));
	ct_use(dk, sizeof(dk));
	free(ws);
	return(0);
}
