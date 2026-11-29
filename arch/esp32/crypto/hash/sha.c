/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * miniPhi - RTOS                                                          *
 * Copyright (C) 2026  Michael VERGOZ                                      *
 *                                                                         *
 * This program is free software; you can redistribute it and/or modify    *
 * it under the terms of the GNU General Public License as published by    *
 * the Free Software Foundation; either version 3 of the License, or       *
 * (at your option) any later version.                                     *
 *                                                                         *
 * This program is distributed in the hope that it will be useful,         *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of          *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the           *
 * GNU General Public License for more details.                            *
 *                                                                         *
 * You should have received a copy of the GNU General Public License       *
 * along with this program; if not, write to the Free Software Foundation, *
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301  USA       *
 *                                                                         *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#include <mp.h>

#ifdef ESP32C6

#include <string.h>
#include "../engine.h"

/**
@defgroup mpArchESP32Sha SHA

@ingroup mpArchESP32

Typical SHA on the C6. One engine serves SHA-1 and SHA-256. A context
keeps the chaining value, so a second digest restores it and continues.
The engine is not held across calls: each block locks, restores H,
writes M, then copies H back and clears both. The first byte of a word
sits in the low 8 bits, which is the memory image of the message and
of the digest.

HMAC upstream leaves this core armed between its own calls. Init then
returns NO and the digest stays in software. A context already on the
engine fails closed instead of writing over that MAC.

@{
*/

#define _MODE   0x00UL
#define _START  0x10UL
#define _CONT   0x14UL
#define _BUSY   0x18UL
#define _H      0x40UL
#define _M      0x80UL

#define _SHA1   0
#define _SHA256 2

/* Defined by the HMAC accelerator when that module is linked. */
extern int mp_arch_hmac_engine_busy(void) __attribute__((weak));

typedef struct {
	uint32_t hash[8];
	uint64_t bytes;
	uint8_t block[64];
	uint8_t used;
	uint8_t started;
	uint8_t failed;
} _sha_t;

static void _reset(void) {
	/* Clock on, then a reset pulse. DS and HMAC share this core and hold
	 * it while their own reset bit stays set. */
	c6_write(C6_PCR + 0xCCUL, 1UL | (1UL << 1));
	c6_write(C6_PCR + 0xCCUL, 1UL);
	c6_clr(C6_PCR + 0xE0UL, 1UL << 1);
	c6_clr(C6_PCR + 0xE4UL, 1UL << 1);
}

static void _on(void) {
	static int up;

	if(up)
		return;
	_reset();
	up = 1;
}

static void _clear(void) {
	unsigned int i;

	for(i = 0; i < 8; i++)
		c6_write(C6_SHA + _H + (unsigned long)i * 4UL, 0);
	for(i = 0; i < 16; i++)
		c6_write(C6_SHA + _M + (unsigned long)i * 4UL, 0);
}

static int _idle(void) {
	unsigned long n;

	for(n = 0; n < 1000000UL; n++) {
		if((c6_read(C6_SHA + _BUSY) & 1UL) == 0)
			return(1);
	}
	return(0);
}

static void _word_write(unsigned long addr, const uint8_t *src) {
	unsigned long word;

	memcpy(&word, src, 4);
	c6_write(addr, word);
	mp_arch_crypto_wipe(&word, sizeof(word));
}

static int _busy_hmac(void) {
	return(mp_arch_hmac_engine_busy && mp_arch_hmac_engine_busy());
}

/* hash, block and used stay as they were: export hands them to software */
static void _poison(_sha_t *hw) {
	hw->failed = 1;
}

static int _block(_sha_t *hw, int mode, int words) {
	unsigned char lkey;
	int i;

	if(hw->failed)
		return(0);
	lkey = mp_arch_crypto_lock();
	if(_busy_hmac()) {
		_poison(hw);
		mp_arch_crypto_unlock(lkey);
		return(0);
	}
	_on();
	if(!_idle())
		goto stuck;
	c6_write(C6_SHA + _MODE, (unsigned long)mode);
	if(hw->started) {
		for(i = 0; i < words; i++)
			c6_write(C6_SHA + _H + (unsigned long)i * 4UL, hw->hash[i]);
	}
	for(i = 0; i < 16; i++)
		_word_write(C6_SHA + _M + (unsigned long)i * 4UL, hw->block + i * 4);
	c6_write(C6_SHA + (hw->started ? _CONT : _START), 1UL);
	hw->started = 1;
	if(!_idle())
		goto stuck;
	for(i = 0; i < words; i++)
		hw->hash[i] = (uint32_t)c6_read(C6_SHA + _H + (unsigned long)i * 4UL);
	_clear();
	hw->used = 0;
	mp_arch_crypto_unlock(lkey);
	return(1);
stuck:
	_reset();
	_clear();
	_poison(hw);
	mp_arch_crypto_unlock(lkey);
	return(0);
}

/* bytes taken; on a failure the last full block stays pending in hw->block */
static unsigned int _update(_sha_t *hw, int mode, int words, const uint8_t *data, unsigned int size) {
	unsigned int n, done = 0;

	if(hw->failed)
		return(0);
	while(size) {
		n = 64 - hw->used;
		if(n > size)
			n = size;
		memcpy(hw->block + hw->used, data, n);
		hw->used += n;
		hw->bytes += n;
		data += n;
		size -= n;
		done += n;
		if(hw->used == 64 && !_block(hw, mode, words))
			return(done);
	}
	return(done);
}

/* the H registers hold the digest bytes in memory order, so each word is
 * byte-swapped against the numeric chaining value software keeps */
static mp_bool_t _export(_sha_t *hw, int words, uint32_t *state, uint64_t *bytes, uint8_t *block, unsigned int *used) {
	mp_bool_t started = hw->started ? YES : NO;
	int i;

	if(started)
		for(i = 0; i < words; i++)
			state[i] = __builtin_bswap32(hw->hash[i]);
	*bytes = hw->bytes;
	*used = hw->used;
	memcpy(block, hw->block, hw->used);
	mp_arch_crypto_wipe(hw, sizeof(*hw));
	return(started);
}

static mp_bool_t _init(void *hw, unsigned int size) {
	unsigned char lkey;

	lkey = mp_arch_crypto_lock();
	if(_busy_hmac()) {
		mp_arch_crypto_unlock(lkey);
		return(NO);
	}
	_on();
	mp_arch_crypto_unlock(lkey);
	memset(hw, 0, size);
	return(YES);
}

#ifdef MP_ARCH_SHA1

typedef char _sha1_fit[(sizeof(mp_arch_sha1_t) == sizeof(_sha_t)) ? 1 : -1];

mp_bool_t mp_arch_sha1_init(mp_arch_sha1_t *hw) {
	return(_init(hw, sizeof(*hw)));
}

unsigned int mp_arch_sha1_update(mp_arch_sha1_t *hw, const uint8_t *data, unsigned int size) {
	return(_update((_sha_t *)hw, _SHA1, 5, data, size));
}

mp_bool_t mp_arch_sha1_export(mp_arch_sha1_t *hw, uint32_t state[5], uint64_t *bytes, uint8_t block[64], unsigned int *used) {
	return(_export((_sha_t *)hw, 5, state, bytes, block, used));
}

#endif

#ifdef MP_ARCH_SHA256

typedef char _sha256_fit[(sizeof(mp_arch_sha256_t) == sizeof(_sha_t)) ? 1 : -1];

mp_bool_t mp_arch_sha256_init(mp_arch_sha256_t *hw) {
	return(_init(hw, sizeof(*hw)));
}

unsigned int mp_arch_sha256_update(mp_arch_sha256_t *hw, const uint8_t *data, unsigned int size) {
	return(_update((_sha_t *)hw, _SHA256, 8, data, size));
}

mp_bool_t mp_arch_sha256_export(mp_arch_sha256_t *hw, uint32_t state[8], uint64_t *bytes, uint8_t block[64], unsigned int *used) {
	return(_export((_sha_t *)hw, 8, state, bytes, block, used));
}

#endif

/**@}*/

#else
	#error SHA accelerator is implemented for the ESP32-C6
#endif
