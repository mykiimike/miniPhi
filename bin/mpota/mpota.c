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

int mpota_fail(const char *reason) {
	fprintf(stderr, "%s\n", reason ? reason : "failed");
	return(1);
}

int mpota_version(void) {
	printf("sign %s (%u)\n", mp_ota_sign_name(), (unsigned)MP_OTA_SIGN);
	printf("sign_pq %s (%u)\n", mp_ota_sign_pq_name(), (unsigned)MP_OTA_SIGN_PQ);
	printf("cipher %s (%u)\n", mp_ota_cipher_name(), (unsigned)MP_OTA_CIPHER);
	printf("digest %s (%u)\n", mp_ota_digest_name(), (unsigned)MP_OTA_DIGEST_USED);
	printf("version %u\n", (unsigned)MP_OTA_VERSION);
#ifdef PHI_BUILD_ARCH
	printf("arch %s\n", PHI_BUILD_ARCH);
#endif
#ifdef PHI_BUILD_SERIES
	printf("series %s\n", PHI_BUILD_SERIES);
#endif
#ifdef PHI_BUILD_MCU
	printf("mcu %s\n", PHI_BUILD_MCU);
#endif
#ifdef PHI_BUILD_BOARD
	printf("board %s\n", PHI_BUILD_BOARD);
#endif
#ifdef PHI_BUILD_APP
	printf("app %s\n", PHI_BUILD_APP);
#endif
	return(0);
}

int main(int argc, char **argv) {
	if(argc < 2)
		return(mpota_fail("usage: mpota version | trust new | trust show | generate <file> -o <out> | verify <file>"));
	if(strcmp(argv[1], "version") == 0) {
		if(argc != 2)
			return(mpota_fail("usage: mpota version"));
		return(mpota_version());
	}
	if(strcmp(argv[1], "trust") == 0) {
		if(argc == 3 && strcmp(argv[2], "new") == 0)
			return(mpota_trust_new());
		if(argc == 3 && strcmp(argv[2], "show") == 0)
			return(mpota_trust_show());
		return(mpota_fail("usage: mpota trust new | trust show"));
	}
	if(strcmp(argv[1], "generate") == 0)
		return(mpota_generate(argc - 2, argv + 2));
	if(strcmp(argv[1], "verify") == 0)
		return(mpota_verify(argc - 2, argv + 2));
	return(mpota_fail("usage: mpota version | trust new | trust show | generate <file> -o <out> | verify <file>"));
}
