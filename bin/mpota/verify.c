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

int mpota_verify(int argc, char **argv) {
	uint8_t *image = NULL;
	unsigned int imagelen = 0;
	uint8_t *plain = NULL;
	unsigned int cap = 1;
	mpota_trust_t trust;
	mp_ota_info_t info;
	const char *why = NULL;
	int st;
	int rc = 1;

	memset(&trust, 0, sizeof(trust));
	memset(&info, 0, sizeof(info));
	if(argc != 1)
		return(mpota_fail("usage: mpota verify <file>"));
	st = mpota_read_file(argv[0], &image, &imagelen);
	if(st == -1)
		return(mpota_fail("missing file"));
	if(st != 0)
		return(mpota_fail("file"));
	if(imagelen >= MP_OTA_HEADER_SIZE) {
		uint32_t psz = mp_ota_r32(image + MP_OTA_OFF_PAYLOAD);

		if(psz && psz < imagelen)
			cap = psz;
	}
	plain = (uint8_t *)malloc(cap);
	if(!plain) {
		mp_crypto_wipe(image, imagelen);
		free(image);
		return(mpota_fail("buffer"));
	}
	memset(plain, 0, cap);
	st = mpota_trust_load(&trust, MPOTA_TRUST_PATH);
	if(st == -1)
		why = "missing trust file";
	else if(st != 0)
		why = "bad trust file";
	else if(trust.sign != MP_OTA_SIGN || trust.sign_pq != MP_OTA_SIGN_PQ || trust.cipher != MP_OTA_CIPHER ||
			trust.priv_len != MP_OTA_SIGN_STORE || trust.pub_len != MP_OTA_SIGN_PUB ||
			trust.pq_priv_len != MP_OTA_PQ_PRIV || trust.pq_pub_len != MP_OTA_PQ_PUB)
		why = "suite mismatch";
	else if(mp_ota_check(image, imagelen,
			trust.pub, trust.pub_len,
			MP_OTA_PQ_PUB ? trust.pq_pub : NULL, MP_OTA_PQ_PUB ? trust.pq_pub_len : 0,
			trust.key, MP_OTA_CIPHER_STORE,
			plain, cap, &info, &why) == TRUE) {
		printf("kind %u version %u payload %u\n", info.kind, info.version, info.payload_size);
		rc = 0;
	}
	mp_crypto_wipe(plain, cap);
	free(plain);
	mp_crypto_wipe(image, imagelen);
	free(image);
	mpota_trust_clear(&trust);
	if(rc)
		return(mpota_fail(why));
	return(0);
}
