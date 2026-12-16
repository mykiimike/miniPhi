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

#include "internal.h"

#define MPOTA_PT_LOAD 1

typedef struct {
	uint32_t addr;
	uint32_t size;
	uint64_t off;
} mpota_seg_t;

static int host_le(void) {
	const uint16_t n = 1;

	return(((const uint8_t *)&n)[0] == 1);
}

static int take16(const uint8_t *file, unsigned int len, uint64_t off, uint16_t *out) {
	if(off > len || len - off < 2)
		return(0);
	*out = mp_ota_r16(file + off);
	return(1);
}

static int take32(const uint8_t *file, unsigned int len, uint64_t off, uint32_t *out) {
	if(off > len || len - off < 4)
		return(0);
	*out = mp_ota_r32(file + off);
	return(1);
}

static int take64(const uint8_t *file, unsigned int len, uint64_t off, uint64_t *out) {
	uint32_t lo;
	uint32_t hi;

	if(!take32(file, len, off, &lo) || !take32(file, len, off + 4, &hi))
		return(0);
	*out = (uint64_t)lo | ((uint64_t)hi << 32);
	return(1);
}

static const char *bad(const char **why, const char *text) {
	if(why)
		*why = text;
	return(text);
}

int mpota_elf_payload(const uint8_t *file, unsigned int len,
		uint8_t **payload, uint32_t *payload_size,
		uint16_t *kind, uint32_t *origin, uint32_t *entry,
		const char **why) {
	int elf64;
	uint16_t phentsize;
	uint16_t phnum;
	uint64_t phoff;
	uint64_t e_entry;
	uint64_t span;
	unsigned int i;
	unsigned int nload = 0;
	mpota_seg_t *seg = NULL;
	uint64_t bytes;
	uint8_t *out;
	uint32_t at;

	if(payload)
		*payload = NULL;
	if(why)
		*why = NULL;
	if(!file || !payload || !payload_size || !kind || !origin || !entry)
		return(bad(why, "buffer") ? -1 : -1);
	if(len < 16 || file[0] != 0x7f || file[1] != 'E' || file[2] != 'L' || file[3] != 'F')
		return(0);
	if(!host_le() || file[5] != 1)
		return(bad(why, "elf endian") ? -1 : -1);
	if(file[4] == 1)
		elf64 = 0;
	else if(file[4] == 2)
		elf64 = 1;
	else
		return(bad(why, "elf class") ? -1 : -1);
	if(elf64) {
		if(!take64(file, len, 24, &e_entry) || !take64(file, len, 32, &phoff) ||
				!take16(file, len, 54, &phentsize) || !take16(file, len, 56, &phnum))
			return(bad(why, "elf") ? -1 : -1);
		if(phentsize < 56)
			return(bad(why, "elf") ? -1 : -1);
	}
	else {
		uint32_t ent32;
		uint32_t off32;

		if(!take32(file, len, 24, &ent32) || !take32(file, len, 28, &off32) ||
				!take16(file, len, 42, &phentsize) || !take16(file, len, 44, &phnum))
			return(bad(why, "elf") ? -1 : -1);
		e_entry = ent32;
		phoff = off32;
		if(phentsize < 32)
			return(bad(why, "elf") ? -1 : -1);
	}
	if(e_entry > 0xffffffffull)
		return(bad(why, "elf address") ? -1 : -1);
	if(!phnum)
		return(bad(why, "elf") ? -1 : -1);
	span = (uint64_t)phnum * phentsize;
	if(phoff > len || span > (uint64_t)len - phoff)
		return(bad(why, "elf") ? -1 : -1);
	seg = (mpota_seg_t *)calloc(phnum, sizeof(*seg));
	if(!seg)
		return(bad(why, "buffer") ? -1 : -1);
	for(i = 0; i < phnum; i++) {
		uint64_t base = phoff + (uint64_t)i * phentsize;
		uint32_t type;
		uint64_t poff;
		uint64_t paddr;
		uint64_t filesz;

		if(!take32(file, len, base, &type)) {
			free(seg);
			return(bad(why, "elf") ? -1 : -1);
		}
		if(type != MPOTA_PT_LOAD)
			continue;
		if(elf64) {
			if(!take64(file, len, base + 8, &poff) || !take64(file, len, base + 24, &paddr) ||
					!take64(file, len, base + 32, &filesz)) {
				free(seg);
				return(bad(why, "elf") ? -1 : -1);
			}
		}
		else {
			uint32_t a;
			uint32_t b;
			uint32_t c;

			if(!take32(file, len, base + 4, &a) || !take32(file, len, base + 12, &b) ||
					!take32(file, len, base + 16, &c)) {
				free(seg);
				return(bad(why, "elf") ? -1 : -1);
			}
			poff = a;
			paddr = b;
			filesz = c;
		}
		if(paddr > 0xffffffffull || filesz > 0xffffffffull) {
			free(seg);
			return(bad(why, "elf address") ? -1 : -1);
		}
		if(poff > len || filesz > (uint64_t)len - poff) {
			free(seg);
			return(bad(why, "elf") ? -1 : -1);
		}
		seg[nload].addr = (uint32_t)paddr;
		seg[nload].size = (uint32_t)filesz;
		seg[nload].off = poff;
		nload++;
	}
	if(!nload) {
		free(seg);
		return(bad(why, "elf") ? -1 : -1);
	}
	if(nload == 1) {
		out = (uint8_t *)malloc(seg[0].size ? seg[0].size : 1);
		if(!out) {
			free(seg);
			return(bad(why, "buffer") ? -1 : -1);
		}
		if(seg[0].size)
			memcpy(out, file + seg[0].off, seg[0].size);
		*payload = out;
		*payload_size = seg[0].size;
		*kind = MP_OTA_KIND_XIP;
		*origin = seg[0].addr;
		*entry = (uint32_t)e_entry;
		free(seg);
		return(1);
	}
	bytes = 4;
	for(i = 0; i < nload; i++) {
		bytes += 8ull + seg[i].size;
		if(bytes > 0xffffffffull) {
			free(seg);
			return(bad(why, "elf") ? -1 : -1);
		}
	}
	out = (uint8_t *)malloc((size_t)bytes);
	if(!out) {
		free(seg);
		return(bad(why, "buffer") ? -1 : -1);
	}
	mp_ota_w16(out, (uint16_t)nload);
	mp_ota_w16(out + 2, 0);
	at = 4;
	for(i = 0; i < nload; i++) {
		mp_ota_w32(out + at, seg[i].addr);
		mp_ota_w32(out + at + 4, seg[i].size);
		at += 8;
		if(seg[i].size) {
			memcpy(out + at, file + seg[i].off, seg[i].size);
			at += seg[i].size;
		}
	}
	*payload = out;
	*payload_size = (uint32_t)bytes;
	*kind = MP_OTA_KIND_SEGMENTS;
	*origin = seg[0].addr;
	*entry = (uint32_t)e_entry;
	free(seg);
	return(1);
}
