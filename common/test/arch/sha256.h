/* Host stand-in for an arch SHA256 engine, for the fallback test of common/crypto/hash/sha256. */
#ifndef _MP_TEST_ARCH_SHA256_H
#define _MP_TEST_ARCH_SHA256_H

#include <stdint.h>

typedef struct mp_arch_sha256_s {
	uint32_t hash[8];
	uint64_t bytes;
	uint8_t block[64];
	uint8_t used;
	uint8_t started;
	uint8_t failed;
} mp_arch_sha256_t;

#endif
