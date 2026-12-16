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

/* Host test of the PHY contract. Not linked into the firmware. */

#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_PHY
#include "../phy.c"

static int failed;
static int opens;
static int closes;
static int holds;
static int releases;
static int tunes;
static int links;
static int openRefuse;
static int holdRefuse;
static int reenter;
static mp_phy_t radio;
static mp_phy_t wire;
static int ownerA;
static int ownerB;

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

static void expect(int cond, const char *msg) {
	if(cond)
		return;
	failed++;
	fprintf(stderr, "fail: %s\n", msg);
}

static mp_ret_t _open(mp_phy_t *phy) {
	int closes0;

	opens++;
	if(reenter) {
		closes0 = closes;
		expect(mp_phy_acquire(phy, &ownerA) == FALSE, "reenter acquire in open");
		expect(mp_phy_acquire(phy, &ownerB) == FALSE, "other owner in open");
		expect(mp_phy_owned(phy, &ownerA) == YES, "reserved during open");
		mp_phy_release(phy, &ownerA);
		expect(closes == closes0, "release in open ignored");
		mp_phy_del(phy);
		expect(mp_phy_radio() == phy, "del in open refused");
	}
	if(openRefuse)
		return(FALSE);
	return(TRUE);
}

static void _close(mp_phy_t *phy) {
	(void)phy;
	closes++;
}

static mp_bool_t _ready(mp_phy_t *phy) {
	if(reenter) {
		expect(mp_phy_acquire(phy, &ownerB) == FALSE, "acquire in ready");
		expect(mp_phy_tune(phy, &ownerA, 2437000000UL, 20000000UL) == FALSE, "tune in ready");
	}
	return(YES);
}

static mp_ret_t _hold(mp_phy_t *phy) {
	int releases0;

	holds++;
	if(reenter) {
		releases0 = releases;
		expect(mp_phy_acquire(phy, &ownerA) == FALSE, "reenter acquire in hold");
		expect(mp_phy_tune(phy, &ownerA, 2437000000UL, 20000000UL) == FALSE, "tune in hold");
		mp_phy_release(phy, &ownerA);
		expect(releases == releases0, "release in hold ignored");
		mp_phy_del(phy);
		expect(mp_phy_radio() == phy, "del in hold refused");
	}
	if(holdRefuse)
		return(FALSE);
	return(TRUE);
}

static void _release(mp_phy_t *phy) {
	int releases0;

	releases++;
	if(reenter) {
		releases0 = releases;
		expect(mp_phy_acquire(phy, &ownerB) == FALSE, "acquire in release");
		expect(mp_phy_owned(phy, &ownerA) == YES, "still owned in release");
		mp_phy_release(phy, &ownerA);
		expect(releases == releases0, "nested release ignored");
	}
}

static mp_ret_t _tune(mp_phy_t *phy, unsigned long hz, unsigned long width) {
	(void)hz;
	(void)width;
	tunes++;
	if(reenter) {
		expect(mp_phy_acquire(phy, &ownerA) == FALSE, "acquire in tune");
		expect(mp_phy_tune(phy, &ownerA, 2437000000UL, 20000000UL) == FALSE, "reenter tune");
		mp_phy_release(phy, &ownerA);
		expect(phy->held == YES, "release in tune ignored");
	}
	return(TRUE);
}

static mp_ret_t _link(mp_phy_t *phy, unsigned long bps, int duplex) {
	(void)bps;
	(void)duplex;
	links++;
	if(reenter) {
		expect(mp_phy_link(phy, &ownerA, 100000000UL, 1) == FALSE, "reenter link");
		mp_phy_release(phy, &ownerA);
		expect(phy->held == YES, "release in link ignored");
	}
	return(TRUE);
}

static void _fill(mp_phy_t *phy, mp_phy_kind_t kind) {
	memset(phy, 0, sizeof(*phy));
	phy->kind = kind;
	phy->open = _open;
	phy->close = _close;
	phy->ready = _ready;
	phy->hold = _hold;
	phy->release = _release;
	phy->user = phy;
	if(kind == MP_PHY_RADIO) {
		phy->tune = _tune;
		phy->hz_min = 2412000000UL;
		phy->hz_max = 2484000000UL;
		phy->width_min = 20000000UL;
		phy->width_max = 20000000UL;
	} else
		phy->link = _link;
}

int main(void) {
	mp_kernel_t kernel;
	mp_phy_t *phy;
	mp_phy_t bare;
	int opens0;
	int holds0;
	int closes0;
	int releases0;

	memset(&kernel, 0, sizeof(kernel));
	mp_phy_init(&kernel);
	_fill(&radio, MP_PHY_RADIO);
	_fill(&wire, MP_PHY_ETHERNET);

	expect(mp_phy() == NULL, "empty list");
	expect(mp_phy_add(NULL) == FALSE, "null add");
	expect(mp_phy_add(&radio) == TRUE, "add radio");
	expect(mp_phy_add(&radio) == FALSE, "radio once");
	expect(mp_phy() == &radio, "first medium");
	expect(mp_phy_radio() == &radio, "radio lookup");

	phy = mp_phy_radio();
	expect(mp_phy_acquire(NULL, &ownerA) == FALSE, "null acquire");
	expect(mp_phy_acquire(phy, NULL) == FALSE, "null owner");
	expect(mp_phy_owned(phy, NULL) == NO, "owned null owner");
	expect(mp_phy_owned(NULL, &ownerA) == NO, "owned null phy");
	expect(mp_phy_tune(phy, &ownerA, 2437000000UL, 20000000UL) == FALSE, "tune before acquire");
	expect(tunes == 0, "tune was not called");
	expect(mp_phy_link(phy, &ownerA, 100000000UL, 1) == FALSE, "link before acquire");

	expect(mp_phy_acquire(phy, &ownerA) == TRUE, "acquire");
	expect(opens == 1 && holds == 1, "open then hold");
	expect(mp_phy_owned(phy, &ownerA) == YES, "owned");
	expect(mp_phy_owned(phy, &ownerB) == NO, "other not owned");
	expect(phy->opened == YES && phy->held == YES && phy->owner == &ownerA, "contract state");
	expect(mp_phy_ready(phy, &ownerA) == YES, "ready");
	expect(mp_phy_ready(phy, &ownerB) == NO, "other owner cannot enter driver");

	expect(mp_phy_acquire(phy, &ownerA) == FALSE && opens == 1 && holds == 1, "duplicate acquire refused");
	expect(mp_phy_acquire(phy, &ownerB) == FALSE && opens == 1, "other owner refused");
	expect(mp_phy_tune(phy, &ownerB, 2437000000UL, 20000000UL) == FALSE && tunes == 0, "tune other owner");
	expect(mp_phy_tune(phy, NULL, 2437000000UL, 20000000UL) == FALSE && tunes == 0, "tune null owner");
	expect(mp_phy_tune(phy, &ownerA, 2400000000UL, 20000000UL) == FALSE && tunes == 0, "below the band");
	expect(mp_phy_tune(phy, &ownerA, 2437000000UL, 2000000UL) == FALSE && tunes == 0, "width refused");
	expect(mp_phy_tune(phy, &ownerA, 2437000000UL, 20000000UL) == TRUE, "tune");
	expect(tunes == 1, "tune once");
	expect(mp_phy_hz(phy) == 2437000000UL, "stored hz");
	expect(mp_phy_width(phy) == 20000000UL, "stored width");
	expect(mp_phy_link(phy, &ownerA, 100000000UL, 1) == FALSE && links == 0, "radio has no link");

	mp_phy_del(phy);
	expect(mp_phy_radio() == phy && mp_phy_owned(phy, &ownerA) == YES, "del active refused");

	mp_phy_release(phy, &ownerB);
	expect(releases == 0 && phy->held == YES, "release other owner ignored");
	mp_phy_release(phy, NULL);
	expect(releases == 0 && phy->held == YES, "release null owner ignored");
	mp_phy_release(phy, &ownerA);
	expect(releases == 1 && closes == 1 && phy->held == NO && phy->opened == NO, "released");
	expect(mp_phy_owned(phy, &ownerA) == NO, "unowned after release");
	mp_phy_release(phy, &ownerA);
	expect(releases == 1 && closes == 1, "release without ownership");
	expect(mp_phy_tune(phy, &ownerA, 2437000000UL, 20000000UL) == FALSE && tunes == 1, "tune after release");
	expect(mp_phy_hz(phy) == 0 && mp_phy_width(phy) == 0, "tune cleared");

	openRefuse = 1;
	opens0 = opens;
	holds0 = holds;
	closes0 = closes;
	expect(mp_phy_acquire(phy, &ownerA) == FALSE, "driver refuses open");
	expect(opens == opens0 + 1 && holds == holds0 && closes == closes0, "open rollback skips hold");
	expect(mp_phy_owned(phy, &ownerA) == NO && phy->opened == NO && phy->busy == NO, "open rollback idle");
	openRefuse = 0;

	holdRefuse = 1;
	opens0 = opens;
	holds0 = holds;
	closes0 = closes;
	releases0 = releases;
	expect(mp_phy_acquire(phy, &ownerA) == FALSE, "driver refuses hold");
	expect(opens == opens0 + 1 && holds == holds0 + 1, "hold ran");
	expect(closes == closes0 + 1 && releases == releases0, "hold rollback closes");
	expect(mp_phy_owned(phy, &ownerA) == NO && phy->held == NO && phy->opened == NO, "hold rollback idle");
	holdRefuse = 0;

	expect(mp_phy_acquire(phy, &ownerA) == TRUE, "acquire after rollback");
	mp_phy_release(phy, &ownerA);

	reenter = 1;
	opens0 = opens;
	expect(mp_phy_acquire(phy, &ownerA) == TRUE, "acquire with reentry");
	expect(opens == opens0 + 1 && mp_phy_owned(phy, &ownerA) == YES, "reentry left ownership");
	expect(mp_phy_ready(phy, &ownerA) == YES, "ready with reentry");
	expect(mp_phy_tune(phy, &ownerA, 2437000000UL, 20000000UL) == TRUE, "tune with reentry");
	mp_phy_release(phy, &ownerA);
	expect(mp_phy_owned(phy, &ownerA) == NO, "release after reentry");
	reenter = 0;

	memset(&bare, 0, sizeof(bare));
	bare.hz_min = 1;
	bare.hz_max = 2;
	bare.width_min = 1;
	bare.width_max = 2;
	expect(mp_phy_acquire(&bare, &ownerA) == FALSE, "missing open");
	bare.open = _open;
	bare.close = _close;
	expect(mp_phy_acquire(&bare, &ownerA) == FALSE, "missing hold");
	expect(bare.opened == NO && bare.owner == NULL, "missing hold rolled back");
	bare.opened = YES;
	bare.held = YES;
	bare.owner = &ownerA;
	expect(mp_phy_tune(&bare, &ownerA, 1, 1) == FALSE, "missing tune");
	expect(mp_phy_ready(&bare, &ownerA) == NO, "missing ready");
	expect(mp_phy_link(&bare, &ownerA, 1, 1) == FALSE, "missing link");
	bare.opened = NO;
	bare.held = NO;
	bare.owner = NULL;

	expect(mp_phy_add(&wire) == TRUE, "add ethernet");
	phy = &wire;
	expect(phy->kind == MP_PHY_ETHERNET, "ethernet kind");
	expect(mp_phy_radio() == &radio, "radio stays first");
	expect(mp_phy_link(phy, &ownerA, 100000000UL, 1) == FALSE && links == 0, "link before ethernet acquire");
	expect(mp_phy_acquire(phy, &ownerA) == TRUE, "ethernet acquire");
	expect(mp_phy_link(phy, &ownerB, 100000000UL, 1) == FALSE && links == 0, "link other owner");
	expect(mp_phy_link(phy, &ownerA, 100000000UL, 1) == TRUE && links == 1, "link");
	expect(mp_phy_tune(phy, &ownerA, 2437000000UL, 20000000UL) == FALSE, "ethernet has no tune");

	reenter = 1;
	expect(mp_phy_link(phy, &ownerA, 100000000UL, 1) == TRUE && links == 2, "link with reentry");
	reenter = 0;

	mp_phy_del(&wire);
	expect(mp_phy() == &radio && wire.owner == &ownerA, "del active ethernet refused");
	mp_phy_release(&wire, &ownerA);
	expect(wire.opened == NO && wire.owner == NULL, "ethernet released");
	mp_phy_del(&wire);
	expect(mp_phy() == &radio, "ethernet dropped");
	mp_phy_del(&radio);
	expect(mp_phy() == NULL && mp_phy_radio() == NULL, "list empty");

	if(failed) {
		fprintf(stderr, "%d failed\n", failed);
		return(1);
	}
	printf("ok\n");
	return(0);
}
