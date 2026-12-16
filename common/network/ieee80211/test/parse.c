/* Host test of IEEE 802.11 FCS and SSID parse. Not linked into the firmware. */

#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_IEEE80211
#define MP_IEEE80211_PARSE_ONLY
#include "../ieee80211.c"

static int failed;

static void expect(int ok, const char *what) {
	if(!ok) {
		fprintf(stderr, "ieee80211: %s\n", what);
		failed++;
	}
}

static void fcs_write(unsigned char *mpdu, unsigned long length) {
	unsigned long crc = 0xffffffffUL;
	unsigned long i;
	unsigned b;

	for(i = 0; i < length; i++) {
		crc ^= mpdu[i];
		for(b = 0; b < 8; b++) {
			if(crc & 1UL)
				crc = (crc >> 1) ^ 0xedb88320UL;
			else
				crc >>= 1;
		}
	}
	crc = ~crc;
	mpdu[length] = (unsigned char)crc;
	mpdu[length + 1] = (unsigned char)(crc >> 8);
	mpdu[length + 2] = (unsigned char)(crc >> 16);
	mpdu[length + 3] = (unsigned char)(crc >> 24);
}

int main(void) {
	unsigned char beacon[64];
	char ssid[33];
	unsigned n = 7;

	memset(beacon, 0, sizeof(beacon));
	beacon[0] = 0x80;
	beacon[36] = 0;
	beacon[37] = n;
	memcpy(beacon + 38, "miniPhi", n);
	fcs_write(beacon, 36 + 2 + n);

	memset(ssid, 0x5a, sizeof(ssid));
	expect(mp_ieee80211_fcs_ok(beacon, 36 + 2 + n + 4) == YES, "good fcs");
	expect(mp_ieee80211_ssid(beacon, 36 + 2 + n + 4, ssid, sizeof(ssid)) == TRUE, "ssid present");
	expect(strcmp(ssid, "miniPhi") == 0, "ssid text");
	expect(ssid[n] == 0 && ssid[n + 1] == 0 && ssid[32] == 0, "ssid tail zero");

	beacon[10] ^= 1;
	expect(mp_ieee80211_fcs_ok(beacon, 36 + 2 + n + 4) == NO, "bad fcs");
	expect(mp_ieee80211_ssid(beacon, 36 + 2 + n + 4, ssid, sizeof(ssid)) == FALSE, "bad ssid");

	if(failed)
		return(1);
	printf("ieee80211 parse ok\n");
	return(0);
}
