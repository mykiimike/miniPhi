/* Host check of the mode index. Not linked into the firmware.
 * GCM decryption is not a streaming operation. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER
#define SUPPORT_COMMON_CRYPTO_CIPHER_AES
#define MP_CRYPTO_AES_BITS 128
#define SUPPORT_COMMON_CRYPTO_MODE
#define SUPPORT_COMMON_CRYPTO_MODE_CBC
#define SUPPORT_COMMON_CRYPTO_MODE_CTR
#define SUPPORT_COMMON_CRYPTO_MODE_GCM
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/aes.h>
#include <crypto/cipher.h>
#include <crypto/ct.h>
#include <crypto/mode.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../cipher/aes/aes.c"
#include "../../cipher/index.c"
#include "../../ct/ct.c"
#include "../cbc/cbc.c"
#include "../ctr/ctr.c"
#include "../gcm/gcm.c"
#include "../index.c"

int main(void) {
	mp_crypto_cipher_t cipher;
	mp_crypto_cipher_mode_t mode;
	uint8_t key[16];
	uint8_t iv[16];
	uint8_t niv[12];
	int n;
	int saw = 0;

	if(mp_crypto_cipher_mode_count() != 1)
		return(host_fail("mode count"));
	for(n = 0; n < mp_crypto_cipher_mode_count(); n++) {
		const mp_crypto_cipher_mode_algo_t *algo = mp_crypto_cipher_mode_at(n);

		if(!algo || !mp_crypto_cipher_mode_find(algo->name))
			return(host_fail("mode at"));
		saw++;
	}
	if(saw != 1 || mp_crypto_cipher_mode_at(1) != NULL || mp_crypto_cipher_mode_find("nope") != NULL)
		return(host_fail("mode find"));
	if(mp_crypto_cipher_mode_find("gcm") == NULL || mp_crypto_cipher_mode_find("CBC") != NULL || mp_crypto_cipher_mode_find("CTR") != NULL)
		return(host_fail("mode case"));
	host_fill(key, sizeof(key));
	host_fill(iv, sizeof(iv));
	host_fill(niv, sizeof(niv));
	if(mp_crypto_cipher_init(&cipher, "AES", key, 16) != TRUE)
		return(host_fail("mode cipher"));
	if(mp_crypto_cipher_mode_init(&mode, "GCM", &cipher, niv, 12, FALSE) == TRUE)
		return(host_fail("mode gcm dec"));
	host_invalid_n++;
	if(mp_crypto_cipher_mode_init(&mode, "GCM", &cipher, niv, 12, TRUE) != TRUE)
		return(host_fail("mode gcm enc"));
	mp_crypto_cipher_mode_free(&mode);
	if(mp_crypto_cipher_mode_init(&mode, "CBC", &cipher, iv, 16, TRUE) != FALSE)
		return(host_fail("mode cbc"));
	host_invalid_n++;
	if(mp_crypto_cipher_mode_init(&mode, "CTR", &cipher, iv, 16, TRUE) != FALSE)
		return(host_fail("mode ctr"));
	host_invalid_n++;
	mp_crypto_cipher_free(&cipher);
	host_report("mode");
	return(0);
}
