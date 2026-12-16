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

/* Host test of IEEE 802.11 station lifecycle. Not linked into the firmware. */

#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_PHY
#define SUPPORT_COMMON_FRAME
#define SUPPORT_COMMON_IEEE80211
#include <mp.h>
#include "../../frame/frame.h"
#include "../ieee80211.h"
#include "../../../phy/phy.c"
#include "../../frame/frame.c"
#include "../ieee80211.c"

#define HZ_CH1  2412000000UL
#define HZ_CH6  2437000000UL
#define HZ_CH14 2484000000UL

static int failed;

static mp_phy_t radio_a;
static mp_phy_t radio_b;
static mp_net_frame_t mac_a;
static mp_net_frame_t mac_b;
static mp_ieee80211_t sta_a;
static mp_ieee80211_t sta_b;

static unsigned char addr_a[6] = { 0x02, 0x00, 0x00, 0x00, 0x00, 0x0a };
static unsigned char addr_b[6] = { 0x02, 0x00, 0x00, 0x00, 0x00, 0x0b };

static int acquire_a;
static int release_a;
static int release_b;
static int tune_a;
static int fail_acquire_a;
static int fail_tune_a;
static int fail_up_a;
static int fail_rx_a;
static int up_a;
static int down_a;
static int rx_a;
static const void *mac_owner_a;
static unsigned char tx_mpdu[128];
static unsigned long tx_length;
static unsigned char rx_mpdu[128];
static unsigned long rx_length;
static int rx_ready;
static int recycled;
static int reenter_start;
static int reenter_stop;
static mp_ieee80211_t *reenter_ctx;
static mp_net_frame_t *reenter_frame;
static unsigned long reenter_hz;

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

static void expect(int cond, const char *msg) {
	if(cond)
		return;
	failed++;
	fprintf(stderr, "fail: %s\n", msg);
}

static mp_ret_t radio_open(mp_phy_t *phy) {
	if(phy == &radio_a) {
		acquire_a++;
		if(fail_acquire_a)
			return(FALSE);
		if(reenter_start && reenter_ctx) {
			expect(mp_ieee80211_start(reenter_ctx, reenter_frame, reenter_hz) == FALSE,
				"reenter start during acquire");
		}
		if(reenter_stop && reenter_ctx) {
			expect(mp_ieee80211_stop(reenter_ctx) == FALSE, "stop refused during acquire");
			expect(release_a == 0, "reenter stop during acquire ignored");
		}
	}
	return(TRUE);
}

static mp_ret_t radio_hold(mp_phy_t *phy) {
	(void)phy;
	return(TRUE);
}

static mp_ret_t radio_tune(mp_phy_t *phy, unsigned long hz, unsigned long width) {
	(void)hz;
	(void)width;
	if(phy == &radio_a) {
		tune_a++;
		if(fail_tune_a)
			return(FALSE);
	}
	return(TRUE);
}

static void radio_close(mp_phy_t *phy) {
	if(phy == &radio_a)
		release_a++;
	else
		release_b++;
}

static mp_ret_t _up_a(mp_net_frame_t *frame, const void *owner) {
	if(!frame || !mp_phy_owned(frame->phy, owner))
		return(FALSE);
	up_a++;
	mac_owner_a = owner;
	if(fail_up_a)
		return(FALSE);
	return(TRUE);
}

static mp_ret_t _up_b(mp_net_frame_t *frame, const void *owner) {
	if(!frame || !mp_phy_owned(frame->phy, owner))
		return(FALSE);
	return(TRUE);
}

static void _down_a(mp_net_frame_t *frame) {
	expect(mp_phy_owned(frame->phy, mac_owner_a), "MAC down before PHY release");
	down_a++;
	mac_owner_a = NULL;
}

static void _down_b(mp_net_frame_t *frame) {
	(void)frame;
}

static mp_ret_t _rx_a(mp_net_frame_t *frame) {
	(void)frame;
	rx_a++;
	if(fail_rx_a)
		return(FALSE);
	return(TRUE);
}

static mp_ret_t _rx_b(mp_net_frame_t *frame) {
	(void)frame;
	return(TRUE);
}

static const unsigned char *_addr_a(mp_net_frame_t *frame) {
	(void)frame;
	return(addr_a);
}

static const unsigned char *_addr_b(mp_net_frame_t *frame) {
	(void)frame;
	return(addr_b);
}

static mp_ret_t _tx_a(mp_net_frame_t *frame, const unsigned char *mpdu, unsigned long length) {
	(void)frame;
	expect(mp_ieee80211_stop(&sta_a) == FALSE, "stop refused during tx");
	expect(sta_a.up == YES && mp_phy_owned(&radio_a, &sta_a), "cannot stop mid-tx");
	if(!mpdu || length > sizeof(tx_mpdu))
		return(FALSE);
	memcpy(tx_mpdu, mpdu, length);
	tx_length = length;
	return(TRUE);
}

static mp_ret_t _tx_b(mp_net_frame_t *frame, const unsigned char *mpdu, unsigned long length) {
	(void)frame;
	(void)mpdu;
	(void)length;
	return(TRUE);
}

static mp_ret_t _recv_a(mp_net_frame_t *frame, const unsigned char **mpdu, unsigned long *length) {
	(void)frame;
	if(!rx_ready || !mpdu || !length)
		return(FALSE);
	*mpdu = rx_mpdu;
	*length = rx_length;
	rx_ready = 0;
	return(TRUE);
}

static mp_ret_t _recv_b(mp_net_frame_t *frame, const unsigned char **mpdu, unsigned long *length) {
	(void)frame;
	(void)mpdu;
	(void)length;
	return(FALSE);
}

static mp_ret_t _recycle_a(mp_net_frame_t *frame) {
	(void)frame;
	recycled++;
	return(TRUE);
}

static mp_ret_t _recycle_b(mp_net_frame_t *frame) {
	(void)frame;
	return(TRUE);
}

static void fill_mac(mp_net_frame_t *frame, mp_phy_t *phy,
	mp_ret_t (*up)(mp_net_frame_t *, const void *),
	void (*down)(mp_net_frame_t *),
	mp_ret_t (*rx)(mp_net_frame_t *),
	const unsigned char *(*addr)(mp_net_frame_t *),
	mp_ret_t (*tx)(mp_net_frame_t *, const unsigned char *, unsigned long),
	mp_ret_t (*recv)(mp_net_frame_t *, const unsigned char **, unsigned long *),
	mp_ret_t (*recycle)(mp_net_frame_t *)) {
	memset(frame, 0, sizeof(*frame));
	frame->phy = phy;
	frame->up = up;
	frame->down = down;
	frame->rx = rx;
	frame->addr = addr;
	frame->tx = tx;
	frame->recv = recv;
	frame->recycle = recycle;
}

static void reset_fakes(void) {
	acquire_a = 0;
	release_a = release_b = 0;
	tune_a = 0;
	fail_acquire_a = fail_tune_a = fail_up_a = fail_rx_a = 0;
	up_a = down_a = rx_a = 0;
	mac_owner_a = NULL;
	tx_length = 0;
	rx_length = 0;
	rx_ready = 0;
	recycled = 0;
	reenter_start = 0;
	reenter_stop = 0;
	reenter_ctx = NULL;
	reenter_frame = NULL;
	reenter_hz = 0;
	memset(tx_mpdu, 0, sizeof(tx_mpdu));
	memset(rx_mpdu, 0, sizeof(rx_mpdu));
	memset(&sta_a, 0, sizeof(sta_a));
	memset(&sta_b, 0, sizeof(sta_b));
	radio_a = (mp_phy_t) {
		.kind = MP_PHY_RADIO, .open = radio_open, .close = radio_close,
		.hold = radio_hold, .tune = radio_tune,
		.hz_min = HZ_CH1, .hz_max = HZ_CH14,
		.width_min = 20000000UL, .width_max = 20000000UL
	};
	radio_b = radio_a;
	fill_mac(&mac_a, &radio_a, _up_a, _down_a, _rx_a, _addr_a, _tx_a, _recv_a, _recycle_a);
	fill_mac(&mac_b, &radio_b, _up_b, _down_b, _rx_b, _addr_b, _tx_b, _recv_b, _recycle_b);
}

static void inject_mgmt(unsigned type, const unsigned char *tx, const unsigned char *bssid,
	const char *ssid) {
	unsigned n = 0;
	unsigned long body;

	while(ssid[n])
		n++;
	memset(rx_mpdu, 0, sizeof(rx_mpdu));
	rx_mpdu[0] = (unsigned char)type;
	memcpy(rx_mpdu + 10, tx, 6);
	memcpy(rx_mpdu + 16, bssid, 6);
	if(type == 0x80 || type == 0x50) {
		rx_mpdu[36] = 0;
		rx_mpdu[37] = (unsigned char)n;
		memcpy(rx_mpdu + 38, ssid, n);
		body = 36 + 2 + n;
	} else {
		rx_mpdu[24] = 0;
		rx_mpdu[25] = (unsigned char)n;
		memcpy(rx_mpdu + 26, ssid, n);
		body = 24 + 2 + n;
	}
	ieee80211_fcs_write(rx_mpdu, body);
	rx_length = body + 4;
	rx_ready = 1;
}

int main(void) {
	unsigned char tx_beacon[6] = { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 };
	unsigned char bssid_beacon[6] = { 0x02, 0xaa, 0xbb, 0xcc, 0xdd, 0xee };
	unsigned char tx_probe[6] = { 0x02, 0x66, 0x77, 0x88, 0x99, 0x00 };
	unsigned char bssid_wild[6] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
	int acquire0;
	int tune0;

	reset_fakes();

	expect(mp_ieee80211_start(NULL, &mac_a, HZ_CH1) == FALSE, "null ctx");
	expect(mp_ieee80211_start(&sta_a, NULL, HZ_CH1) == FALSE, "null frame");
	expect(mp_ieee80211_start(&sta_a, &mac_a, 0) == FALSE, "zero hz");
	expect(mp_ieee80211_start(&sta_a, &mac_a, 2412500000UL) == FALSE, "inexact channel");
	expect(mp_ieee80211_start(&sta_a, &mac_a, 2407000000UL) == FALSE, "below channel 1");
	expect(mp_ieee80211_start(&sta_a, &mac_a, 2482000000UL) == FALSE, "gap before 14");
	expect(acquire_a == 0 && sta_a.up != YES, "bad start leaves the station down");

	expect(mp_ieee80211_start(&sta_a, &mac_a, HZ_CH1) == TRUE, "start a");
	expect(sta_a.up == YES && sta_a.hz == HZ_CH1 && sta_a.frame == &mac_a, "a live");
	expect(mp_phy_owned(&radio_a, &sta_a) && mac_owner_a == &sta_a, "a owns phy and mac");
	expect(mp_phy_hz(&radio_a) == HZ_CH1 && mp_phy_width(&radio_a) == 20000000UL, "tuned 20 MHz");
	acquire0 = acquire_a;
	tune0 = tune_a;
	expect(mp_ieee80211_start(&sta_a, &mac_a, HZ_CH1) == TRUE, "same start idempotent");
	expect(acquire_a == acquire0 && tune_a == tune0 && sta_a.hz == HZ_CH1, "idempotent keeps the carrier");
	expect(mp_ieee80211_start(&sta_a, &mac_a, HZ_CH6) == FALSE, "started other frequency refused");
	expect(sta_a.up == YES && sta_a.hz == HZ_CH1 && mp_phy_hz(&radio_a) == HZ_CH1, "refused retune does not lie");
	expect(mp_ieee80211_start(&sta_a, &mac_b, HZ_CH1) == FALSE, "started other frame refused");
	expect(sta_a.frame == &mac_a && mp_phy_owned(&radio_a, &sta_a), "refused frame keeps the first mac");

	expect(mp_ieee80211_start(&sta_b, &mac_a, HZ_CH1) == FALSE, "competing same phy");
	expect(sta_b.up != YES && sta_b.frame == NULL && mp_phy_owned(&radio_a, &sta_a), "competitor rolled back");
	expect(sta_a.up == YES, "holder stays up");

	expect(mp_ieee80211_start(&sta_b, &mac_b, HZ_CH6) == TRUE, "second independent context");
	expect(sta_b.up == YES && sta_b.hz == HZ_CH6 && mp_phy_owned(&radio_b, &sta_b), "b live on its phy");
	expect(sta_a.up == YES && sta_a.hz == HZ_CH1, "a stays on channel 1");

	expect(mp_ieee80211_beacon(&sta_a, "miniPhi") == TRUE, "beacon");
	expect(tx_length > 24, "beacon length");
	expect(memcmp(tx_mpdu + 10, addr_a, 6) == 0, "beacon transmitter");
	expect(memcmp(tx_mpdu + 16, addr_a, 6) == 0, "beacon bssid");
	expect(mp_ieee80211_probe(&sta_a, "miniPhi") == TRUE, "probe");
	expect(memcmp(tx_mpdu + 10, addr_a, 6) == 0, "probe transmitter");
	expect(memcmp(tx_mpdu + 16, bssid_wild, 6) == 0, "probe bssid broadcast");

	inject_mgmt(0x80, tx_beacon, bssid_beacon, "heardNet");
	expect(mp_ieee80211_poll(&sta_a) == TRUE, "poll beacon");
	expect(strcmp(mp_ieee80211_heard_ssid(&sta_a), "heardNet") == 0, "heard ssid");
	expect(memcmp(mp_ieee80211_heard_transmitter(&sta_a), tx_beacon, 6) == 0, "heard transmitter");
	expect(memcmp(mp_ieee80211_heard_bssid(&sta_a), bssid_beacon, 6) == 0, "heard bssid");
	expect(mp_ieee80211_heard(&sta_a) == 1 && recycled == 1, "heard count");
	expect(mp_ieee80211_heard(&sta_b) == 0, "b heard independent");

	inject_mgmt(0x40, tx_probe, bssid_wild, "");
	expect(mp_ieee80211_poll(&sta_a) == TRUE, "poll wildcard probe");
	expect(memcmp(mp_ieee80211_heard_transmitter(&sta_a), tx_probe, 6) == 0, "probe heard transmitter");
	expect(memcmp(mp_ieee80211_heard_bssid(&sta_a), bssid_wild, 6) == 0, "probe heard broadcast bssid");
	expect(mp_ieee80211_heard(&sta_a) == 2, "second heard");

	mp_ieee80211_stop(&sta_a);
	expect(sta_a.up != YES && sta_a.hz == 0 && sta_a.frame == NULL, "a stopped");
	expect(radio_a.owner == NULL && release_a == 1 && down_a == 1, "a released phy and mac");
	expect(mp_ieee80211_heard(&sta_a) == 2, "stop preserves reception stats");
	expect(sta_b.up == YES && mp_phy_owned(&radio_b, &sta_b), "stop a leaves b");
	expect(mp_ieee80211_start(&sta_a, &mac_a, HZ_CH6) == TRUE, "change channel after stop");
	expect(mp_ieee80211_heard(&sta_a) == 0 && mp_phy_hz(&radio_a) == HZ_CH6, "new session");
	mp_ieee80211_stop(&sta_a);
	mp_ieee80211_stop(&sta_b);
	expect(sta_b.up != YES && radio_b.owner == NULL && release_b == 1, "b stopped");

	reset_fakes();
	fail_tune_a = 1;
	expect(mp_ieee80211_start(&sta_a, &mac_a, HZ_CH1) == FALSE, "tune rollback");
	expect(sta_a.up != YES && sta_a.acquired != YES && radio_a.owner == NULL, "tune failure released");
	expect(release_a == 1 && down_a == 0 && up_a == 0, "tune failure never brought mac up");

	reset_fakes();
	fail_up_a = 1;
	expect(mp_ieee80211_start(&sta_a, &mac_a, HZ_CH14) == FALSE, "up rollback");
	expect(sta_a.up != YES && radio_a.owner == NULL && release_a == 1, "up failure released phy");
	expect(down_a == 0, "failed up is not downed");

	reset_fakes();
	fail_rx_a = 1;
	expect(mp_ieee80211_start(&sta_a, &mac_a, HZ_CH1) == FALSE, "rx rollback");
	expect(sta_a.up != YES && radio_a.owner == NULL && release_a == 1 && down_a == 1, "rx failure down and release");

	reset_fakes();
	fail_acquire_a = 1;
	expect(mp_ieee80211_start(&sta_a, &mac_a, HZ_CH1) == FALSE, "acquire rollback");
	expect(sta_a.up != YES && release_a == 0 && radio_a.owner == NULL, "failed acquire is not released");

	reset_fakes();
	reenter_start = 1;
	reenter_stop = 1;
	reenter_ctx = &sta_a;
	reenter_frame = &mac_a;
	reenter_hz = HZ_CH1;
	expect(mp_ieee80211_start(&sta_a, &mac_a, HZ_CH1) == TRUE, "start survives reentry");
	expect(sta_a.up == YES && mp_phy_owned(&radio_a, &sta_a) && acquire_a == 1, "reentry did not nest start");
	reenter_start = 0;
	reenter_stop = 0;
	expect(mp_ieee80211_beacon(&sta_a, "miniPhi") == TRUE, "beacon after reentry");
	mp_ieee80211_stop(&sta_a);
	expect(sta_a.up != YES && radio_a.owner == NULL, "stop after reentry");

	if(failed) {
		fprintf(stderr, "%d failed\n", failed);
		return(1);
	}
	printf("ieee80211 lifecycle ok\n");
	return(0);
}
