/* cttaint-sca */
/* ChaCha20-Poly1305. The 32-byte key is secret. Nonce, AAD and plaintext are
 * public. Ciphertext and tag are unpoisoned after encrypt, then decrypt runs
 * so the tag check sees a public tag and a secret key. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER_CHACHA20
#define SUPPORT_COMMON_CRYPTO_MAC_POLY1305
#define SUPPORT_COMMON_CRYPTO_MODE_CHACHA20_POLY1305
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/chacha20.h>
#include <crypto/poly1305.h>
#include <crypto/chacha20_poly1305.h>
#include "harness.h"

#define _le32 _cc_le32
#define _le32_put _cc_le32_put
#include "../../crypto/cipher/chacha20/chacha20.c"
#undef _le32
#undef _le32_put
#include "../../crypto/mac/poly1305/poly1305.c"
#include "../../crypto/mode/chacha20_poly1305/chacha20_poly1305.c"

int main(void) {
	uint8_t key[32], nonce[12], aad[8], pt[40], ct[40], tag[16], back[40];

	ct_set(key, sizeof(key), 0x11);
	ct_set(nonce, sizeof(nonce), 0x22);
	ct_set(aad, sizeof(aad), 0x33);
	ct_set(pt, sizeof(pt), 0x44);
	ct_set(ct, sizeof(ct), 0);
	ct_set(tag, sizeof(tag), 0);
	ct_set(back, sizeof(back), 0);
	ct_poison(key, sizeof(key));
	ct_sink_byte = (uint8_t)mp_crypto_chacha20_poly1305_encrypt(key, sizeof(key), nonce, sizeof(nonce),
		aad, sizeof(aad), pt, sizeof(pt), ct, tag);
	ct_public(ct, sizeof(ct));
	ct_public(tag, sizeof(tag));
	mp_crypto_chacha20_poly1305_decrypt(key, sizeof(key), nonce, sizeof(nonce),
		aad, sizeof(aad), ct, sizeof(ct), tag, back);
	ct_public(back, sizeof(back));
	ct_use(back, sizeof(back));
	return(0);
}
