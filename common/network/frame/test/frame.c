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

/* Host test of the frame MAC contract. Not linked into the firmware. */

#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_PHY
#define SUPPORT_COMMON_FRAME
#include <mp.h>
#include "../frame.h"
#include "../frame.c"

static int failed;
static mp_phy_t radio_a;
static mp_phy_t radio_b;
static mp_net_frame_t mac_a;
static mp_net_frame_t mac_b;
static unsigned char addr_a[6] = { 0x02, 0x00, 0x00, 0x00, 0x00, 0x0a };
static unsigned char addr_b[6] = { 0x02, 0x00, 0x00, 0x00, 0x00, 0x0b };
static const void *owner_a = "owner-a";
static const void *owner_b = "owner-b";
static const void *seen_owner;

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

static void expect(int cond, const char *msg) {
	if(cond)
		return;
	failed++;
	fprintf(stderr, "fail: %s\n", msg);
}

static mp_ret_t _up(mp_net_frame_t *frame, const void *owner) {
	if(!frame || !owner)
		return(FALSE);
	seen_owner = owner;
	return(TRUE);
}

static void _down(mp_net_frame_t *frame) {
	(void)frame;
}

static mp_ret_t _rx(mp_net_frame_t *frame) {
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

static mp_ret_t _tx(mp_net_frame_t *frame, const unsigned char *mpdu, unsigned long length) {
	(void)frame;
	(void)mpdu;
	(void)length;
	return(TRUE);
}

static mp_ret_t _recv(mp_net_frame_t *frame, const unsigned char **mpdu, unsigned long *length) {
	(void)frame;
	(void)mpdu;
	(void)length;
	return(FALSE);
}

static mp_ret_t _recycle(mp_net_frame_t *frame) {
	(void)frame;
	return(TRUE);
}

static void _fill(mp_net_frame_t *frame, mp_phy_t *phy, const unsigned char *(*addr)(mp_net_frame_t *)) {
	memset(frame, 0, sizeof(*frame));
	frame->phy = phy;
	frame->up = _up;
	frame->down = _down;
	frame->rx = _rx;
	frame->addr = addr;
	frame->tx = _tx;
	frame->recv = _recv;
	frame->recycle = _recycle;
	frame->user = frame;
}

int main(void) {
	mp_net_frame_t bare;

	memset(&radio_a, 0, sizeof(radio_a));
	memset(&radio_b, 0, sizeof(radio_b));
	radio_a.kind = MP_PHY_RADIO;
	radio_b.kind = MP_PHY_RADIO;
	_fill(&mac_a, &radio_a, _addr_a);
	_fill(&mac_b, &radio_b, _addr_b);

	expect(mp_net_frame_valid(NULL) == NO, "null frame");
	expect(mp_net_frame_valid(&mac_a) == YES, "mac a valid");
	expect(mp_net_frame_valid(&mac_b) == YES, "mac b valid");
	expect(mac_a.phy == &radio_a && mac_b.phy == &radio_b, "distinct phy bindings");
	expect(mac_a.phy != mac_b.phy, "two phys");
	expect(mac_a.addr(&mac_a)[5] == 0x0a, "mac a address");
	expect(mac_b.addr(&mac_b)[5] == 0x0b, "mac b address");
	expect(mac_a.up(&mac_a, owner_a) == TRUE && seen_owner == owner_a, "mac a owner");
	expect(mac_b.up(&mac_b, owner_b) == TRUE && seen_owner == owner_b, "mac b owner");

	memset(&bare, 0, sizeof(bare));
	expect(mp_net_frame_valid(&bare) == NO, "empty face");
	_fill(&bare, &radio_a, _addr_a);
	bare.phy = NULL;
	expect(mp_net_frame_valid(&bare) == NO, "missing phy");
	_fill(&bare, &radio_a, _addr_a);
	bare.up = NULL;
	expect(mp_net_frame_valid(&bare) == NO, "missing up");
	_fill(&bare, &radio_a, _addr_a);
	bare.down = NULL;
	expect(mp_net_frame_valid(&bare) == NO, "missing down");
	_fill(&bare, &radio_a, _addr_a);
	bare.rx = NULL;
	expect(mp_net_frame_valid(&bare) == NO, "missing rx");
	_fill(&bare, &radio_a, _addr_a);
	bare.addr = NULL;
	expect(mp_net_frame_valid(&bare) == NO, "missing addr");
	_fill(&bare, &radio_a, _addr_a);
	bare.tx = NULL;
	expect(mp_net_frame_valid(&bare) == NO, "missing tx");
	_fill(&bare, &radio_a, _addr_a);
	bare.recv = NULL;
	expect(mp_net_frame_valid(&bare) == NO, "missing recv");
	_fill(&bare, &radio_a, _addr_a);
	bare.recycle = NULL;
	expect(mp_net_frame_valid(&bare) == NO, "missing recycle");
	_fill(&bare, &radio_a, _addr_a);
	bare.user = NULL;
	expect(mp_net_frame_valid(&bare) == YES, "user optional");

	if(failed) {
		fprintf(stderr, "%d failed\n", failed);
		return(1);
	}
	printf("ok\n");
	return(0);
}
