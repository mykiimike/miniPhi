/* cttaint-sca */
/* Software ARIA-128/192/256 encrypt and decrypt. The key is secret.
 * The block and the ciphertext are public: ciphertext is unpoisoned before
 * decrypt. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER_ARIA
#define MP_CRYPTO_ARIA_BITS 128
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include "../../crypto/cipher/aria/aria.h"
#include "harness.h"

#include "../../crypto/cipher/aria/aria.c"

static void one(const uint8_t *key, unsigned int keylen) {
	mp_crypto_aria_t ctx;
	uint8_t k[32], block[16], ct[16], pt[16];

	ct_set(k, keylen, 0);
	memcpy(k, key, keylen);
	ct_set(block, sizeof(block), 0x5a);
	ct_set(ct, sizeof(ct), 0);
	ct_set(pt, sizeof(pt), 0);
	ct_poison(k, keylen);
	ct_sink_byte = (uint8_t)mp_crypto_aria_init(&ctx, k, keylen);
	ct_sink_byte = (uint8_t)mp_crypto_aria_update_block(&ctx, block, sizeof(block), ct);
	ct_public(ct, sizeof(ct));
	ct_sink_byte = (uint8_t)mp_crypto_aria_update_block_inv(&ctx, ct, sizeof(ct), pt);
	ct_public(pt, sizeof(pt));
	ct_use(pt, sizeof(pt));
	mp_crypto_aria_free(&ctx);
	ct_use(k, keylen);
}

int main(void) {
	static const uint8_t k128[16] = {
		0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f
	};
	static const uint8_t k192[24] = {
		0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
		0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17
	};
	static const uint8_t k256[32] = {
		0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
		0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f
	};

	one(k128, 16);
	one(k192, 24);
	one(k256, 32);
	return(0);
}
