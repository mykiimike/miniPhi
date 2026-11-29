/* Host stand-in for an arch AES engine, for the fallback test of common/crypto/cipher/aes. */
#ifndef _MP_TEST_ARCH_AES_H
#define _MP_TEST_ARCH_AES_H

#include <stdint.h>

typedef struct mp_arch_aes_s {
	uint8_t key[32];
	unsigned int keylen;
	int failed;
} mp_arch_aes_t;

#endif
