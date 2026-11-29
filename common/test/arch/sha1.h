/* Host stand-in for an arch SHA1 engine, for the fallback test of common/crypto/hash/sha1. */
#ifndef _MP_TEST_ARCH_SHA1_H
#define _MP_TEST_ARCH_SHA1_H

#include <stdint.h>

typedef struct mp_arch_sha1_s {
	uint32_t hash[5];
	uint64_t bytes;
	uint8_t block[64];
	uint8_t used;
	uint8_t started;
	uint8_t failed;
} mp_arch_sha1_t;

#endif
