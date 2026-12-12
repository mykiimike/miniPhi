/* cttaint-sca */
/* XTS-AES. The two keys and the plaintext are secret. The tweak is the
 * public data-unit number. Ciphertext is published, so it is unpoisoned
 * only after encrypt. One unit is two blocks; one is not a multiple of 16
 * so ciphertext stealing runs. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER_AES
#define MP_CRYPTO_AES_BITS 128
#define SUPPORT_COMMON_CRYPTO_CIPHER_XTS
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/aes.h>
#include <crypto/xts.h>
#include "harness.h"

#include "../../crypto/cipher/aes/aes.c"
#include "../../crypto/cipher/xts/xts.c"

static void unit(mp_crypto_xts_t *ctx, const uint8_t *tweak, unsigned int len) {
	uint8_t pt[32], ct[32], back[32];

	ct_set(pt, sizeof(pt), 0x44);
	ct_set(ct, sizeof(ct), 0);
	ct_set(back, sizeof(back), 0);
	ct_poison(pt, len);
	ct_sink_byte = (uint8_t)mp_crypto_xts_set_tweak(ctx, tweak, 16);
	ct_sink_byte = (uint8_t)mp_crypto_xts_update(ctx, pt, len, ct);
	ct_public(ct, len);
	ct_sink_byte = (uint8_t)mp_crypto_xts_set_tweak(ctx, tweak, 16);
	ct_sink_byte = (uint8_t)mp_crypto_xts_update_inv(ctx, ct, len, back);
	ct_public(back, len);
	ct_use(back, len);
}

int main(void) {
	mp_crypto_xts_t ctx;
	uint8_t key[32], tweak[16];

	ct_set(key, sizeof(key), 0x11);
	ct_set(tweak, sizeof(tweak), 0x22);
	ct_poison(key, sizeof(key));
	ct_sink_byte = (uint8_t)mp_crypto_xts_init(&ctx, key, sizeof(key));
	unit(&ctx, tweak, 32);
	tweak[0] = 0x23;
	unit(&ctx, tweak, 20);
	mp_crypto_xts_free(&ctx);
	return(0);
}
