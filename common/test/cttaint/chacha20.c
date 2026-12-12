/* cttaint-sca */
/* ChaCha20 alone. The key and the plaintext are secret. The nonce and the
 * block counter are public. Ciphertext is published, so it is unpoisoned
 * only after the updates. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER_CHACHA20
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/chacha20.h>
#include "harness.h"

#include "../../crypto/cipher/chacha20/chacha20.c"

int main(void) {
	mp_crypto_chacha20_t ctx;
	uint8_t key[32], nonce[12], pt[70], ct[70];

	ct_set(key, sizeof(key), 0x11);
	ct_set(nonce, sizeof(nonce), 0x22);
	ct_set(pt, sizeof(pt), 0x44);
	ct_set(ct, sizeof(ct), 0);
	ct_poison(key, sizeof(key));
	ct_poison(pt, sizeof(pt));
	ct_sink_byte = (uint8_t)mp_crypto_chacha20_init(&ctx, key, sizeof(key));
	mp_crypto_chacha20_set_nonce(&ctx, nonce, sizeof(nonce));
	mp_crypto_chacha20_set_counter(&ctx, 1);
	ct_sink_byte = (uint8_t)mp_crypto_chacha20_update_block(&ctx, pt, 40, ct);
	ct_sink_byte = (uint8_t)mp_crypto_chacha20_update_block(&ctx, pt + 40, 30, ct + 40);
	ct_public(ct, sizeof(ct));
	ct_use(ct, sizeof(ct));
	mp_crypto_chacha20_free(&ctx);
	return(0);
}
