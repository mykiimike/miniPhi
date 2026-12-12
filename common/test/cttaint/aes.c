/* cttaint-sca */
/* Software AES-128 encrypt and decrypt. The key is secret. The block and the
 * ciphertext are public: ciphertext is unpoisoned before decrypt. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER_AES
#define MP_CRYPTO_AES_BITS 128
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/aes.h>
#include "harness.h"

#include "../../crypto/cipher/aes/aes.c"

int main(void) {
	mp_crypto_aes_t ctx;
	uint8_t key[16], block[16], ct[16], pt[16];

	ct_set(key, sizeof(key), 0x3c);
	ct_set(block, sizeof(block), 0x5a);
	ct_set(ct, sizeof(ct), 0);
	ct_set(pt, sizeof(pt), 0);
	ct_poison(key, sizeof(key));
	/* Length check is public. Do not branch on the return: the schedule may taint it. */
	ct_sink_byte = (uint8_t)mp_crypto_aes_init(&ctx, key, sizeof(key));
	mp_crypto_aes_update_block(&ctx, block, sizeof(block), ct);
	ct_public(ct, sizeof(ct));
	mp_crypto_aes_update_block_inv(&ctx, ct, sizeof(ct), pt);
	ct_public(pt, sizeof(pt));
	ct_use(pt, sizeof(pt));
	mp_crypto_aes_free(&ctx);
	return(0);
}
