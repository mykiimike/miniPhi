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

#ifdef SUPPORT_COMMON_IEEE80211

#define IEEE80211_BEACON_MAX 128
#define IEEE80211_WIDTH_HZ   20000000UL

static unsigned long ieee80211_crc32(const unsigned char *data, unsigned long length) {
	unsigned long crc = 0xffffffffUL;
	unsigned long i;
	unsigned b;

	for(i = 0; i < length; i++) {
		crc ^= data[i];
		for(b = 0; b < 8; b++) {
			if(crc & 1UL)
				crc = (crc >> 1) ^ 0xedb88320UL;
			else
				crc >>= 1;
		}
	}
	return((~crc) & 0xffffffffUL);
}

mp_bool_t mp_ieee80211_fcs_ok(const unsigned char *mpdu, unsigned long length) {
	unsigned long crc;
	unsigned long got;

	if(!mpdu || length < 28)
		return(NO);
	crc = ieee80211_crc32(mpdu, length - 4);
	got = (unsigned long)mpdu[length - 4]
		| ((unsigned long)mpdu[length - 3] << 8)
		| ((unsigned long)mpdu[length - 2] << 16)
		| ((unsigned long)mpdu[length - 1] << 24);
	return(crc == got ? YES : NO);
}

mp_ret_t mp_ieee80211_ssid(const unsigned char *mpdu, unsigned long length,
	char *ssid, unsigned long ssid_max) {
	unsigned long i;
	unsigned type;
	unsigned n;

	if(!ssid || ssid_max < 2)
		return(FALSE);
	memset(ssid, 0, ssid_max);
	if(mp_ieee80211_fcs_ok(mpdu, length) != YES)
		return(FALSE);
	type = mpdu[0] & 0xfc;
	/* Beacon, probe response, probe request. */
	if(type != 0x80 && type != 0x50 && type != 0x40)
		return(FALSE);
	i = 24;
	if(type == 0x80 || type == 0x50)
		i = 36;
	while(i + 2 <= length - 4) {
		n = mpdu[i + 1];
		if(i + 2 + n > length - 4)
			return(FALSE);
		if(mpdu[i] == 0) {
			if(n >= ssid_max)
				n = (unsigned)(ssid_max - 1);
			memcpy(ssid, mpdu + i + 2, n);
			ssid[n] = 0;
			return(TRUE);
		}
		i += 2 + n;
	}
	return(FALSE);
}

#ifndef MP_IEEE80211_PARSE_ONLY

static unsigned ieee80211_channel(unsigned long hz) {
	unsigned long delta;

	if(hz == 2484000000UL)
		return(14);
	if(hz < 2412000000UL || hz > 2472000000UL)
		return(0);
	delta = hz - 2412000000UL;
	if(delta % 5000000UL)
		return(0);
	return((unsigned)(delta / 5000000UL) + 1);
}

static void ieee80211_fcs_write(unsigned char *mpdu, unsigned long length) {
	unsigned long crc = ieee80211_crc32(mpdu, length);

	mpdu[length] = (unsigned char)crc;
	mpdu[length + 1] = (unsigned char)(crc >> 8);
	mpdu[length + 2] = (unsigned char)(crc >> 16);
	mpdu[length + 3] = (unsigned char)(crc >> 24);
}

/* Serialize one station's transitions and I/O, never holding the kernel
 * lock across a MAC or PHY callback. */
static mp_bool_t ieee80211_enter(mp_ieee80211_t *ctx, mp_bool_t require_up) {
	mp_task_lock_t key;

	if(!ctx)
		return(NO);
	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	if(ctx->busy == YES || (require_up && ctx->up != YES)) {
		mp_task_unlock(key);
		return(NO);
	}
	ctx->busy = YES;
	mp_task_unlock(key);
	return(YES);
}

static void ieee80211_leave(mp_ieee80211_t *ctx) {
	mp_task_lock_t key = mp_task_lock(MP_TASK_CEILING_KERNEL);

	ctx->busy = NO;
	mp_task_unlock(key);
}

static void ieee80211_drop(mp_ieee80211_t *ctx) {
	if(ctx->mac == YES && ctx->frame)
		ctx->frame->down(ctx->frame);
	ctx->mac = NO;
	ctx->up = NO;
	if(ctx->acquired == YES && ctx->phy)
		mp_phy_release(ctx->phy, ctx);
	ctx->acquired = NO;
	ctx->phy = NULL;
	ctx->frame = NULL;
	ctx->hz = 0;
}

mp_ret_t mp_ieee80211_start(mp_ieee80211_t *ctx, mp_net_frame_t *frame, unsigned long hz) {
	mp_phy_t *phy;
	mp_ret_t ok;

	if(!ieee80211_channel(hz) || mp_net_frame_valid(frame) != YES)
		return(FALSE);
	phy = frame->phy;
	if(phy->kind != MP_PHY_RADIO || ieee80211_enter(ctx, NO) != YES)
		return(FALSE);
	if(ctx->up == YES) {
		ok = ctx->frame == frame && ctx->phy == phy && ctx->hz == hz;
		ieee80211_leave(ctx);
		return(ok);
	}

	ctx->frame = frame;
	ctx->phy = phy;
	if(mp_phy_acquire(phy, ctx) != TRUE)
		goto fail;
	ctx->acquired = YES;
	if(mp_phy_tune(phy, ctx, hz, IEEE80211_WIDTH_HZ) != TRUE)
		goto fail;
	if(frame->up(frame, ctx) != TRUE)
		goto fail;
	ctx->mac = YES;
	if(frame->rx(frame) != TRUE)
		goto fail;
	/* Keep the last reception across stop until a new session starts. */
	ctx->heard = 0;
	memset(ctx->ssid, 0, sizeof(ctx->ssid));
	memset(ctx->bssid, 0, sizeof(ctx->bssid));
	memset(ctx->transmitter, 0, sizeof(ctx->transmitter));
	ctx->hz = hz;
	ctx->up = YES;
	ieee80211_leave(ctx);
	return(TRUE);

fail:
	ieee80211_drop(ctx);
	ieee80211_leave(ctx);
	return(FALSE);
}

mp_ret_t mp_ieee80211_stop(mp_ieee80211_t *ctx) {
	if(ieee80211_enter(ctx, NO) != YES)
		return(FALSE);
	ieee80211_drop(ctx);
	ieee80211_leave(ctx);
	return(TRUE);
}

static mp_ret_t ieee80211_beacon(mp_ieee80211_t *ctx, const char *ssid) {
	unsigned char mpdu[IEEE80211_BEACON_MAX];
	const unsigned char *addr;
	unsigned n;
	unsigned i;
	unsigned channel;
	unsigned long length;

	addr = ctx->frame->addr(ctx->frame);
	if(!addr)
		return(FALSE);
	n = 0;
	while(n < MP_IEEE80211_SSID_MAX && ssid[n])
		n++;
	channel = ieee80211_channel(ctx->hz);
	if(!channel)
		return(FALSE);
	memset(mpdu, 0, sizeof(mpdu));
	mpdu[0] = 0x80;
	for(i = 0; i < 6; i++)
		mpdu[4 + i] = 0xff;
	for(i = 0; i < 6; i++) {
		mpdu[10 + i] = addr[i];
		mpdu[16 + i] = addr[i];
	}
	mpdu[32] = 0x64;
	mpdu[34] = 0x01;
	length = 36;
	mpdu[length++] = 0;
	mpdu[length++] = n;
	for(i = 0; i < n; i++)
		mpdu[length++] = (unsigned char)ssid[i];
	mpdu[length++] = 1;
	mpdu[length++] = 8;
	mpdu[length++] = 0x82;
	mpdu[length++] = 0x84;
	mpdu[length++] = 0x8b;
	mpdu[length++] = 0x96;
	mpdu[length++] = 0x0c;
	mpdu[length++] = 0x12;
	mpdu[length++] = 0x18;
	mpdu[length++] = 0x24;
	mpdu[length++] = 3;
	mpdu[length++] = 1;
	mpdu[length++] = (unsigned char)channel;
	if(length + 4 > sizeof(mpdu))
		return(FALSE);
	ieee80211_fcs_write(mpdu, length);
	return(ctx->frame->tx(ctx->frame, mpdu, length + 4));
}

static mp_ret_t ieee80211_probe(mp_ieee80211_t *ctx, const char *ssid) {
	unsigned char mpdu[IEEE80211_BEACON_MAX];
	const unsigned char *addr;
	unsigned n;
	unsigned i;
	unsigned long length;

	addr = ctx->frame->addr(ctx->frame);
	if(!addr)
		return(FALSE);
	n = 0;
	while(n < MP_IEEE80211_SSID_MAX && ssid[n])
		n++;
	memset(mpdu, 0, sizeof(mpdu));
	mpdu[0] = 0x40;
	for(i = 0; i < 6; i++)
		mpdu[4 + i] = 0xff;
	for(i = 0; i < 6; i++)
		mpdu[10 + i] = addr[i];
	for(i = 0; i < 6; i++)
		mpdu[16 + i] = 0xff;
	length = 24;
	mpdu[length++] = 0;
	mpdu[length++] = n;
	for(i = 0; i < n; i++)
		mpdu[length++] = (unsigned char)ssid[i];
	if(length + 4 > sizeof(mpdu))
		return(FALSE);
	ieee80211_fcs_write(mpdu, length);
	return(ctx->frame->tx(ctx->frame, mpdu, length + 4));
}

mp_ret_t mp_ieee80211_beacon(mp_ieee80211_t *ctx, const char *ssid) {
	mp_ret_t ok;

	if(!ssid || ieee80211_enter(ctx, YES) != YES)
		return(FALSE);
	ok = ieee80211_beacon(ctx, ssid);
	ieee80211_leave(ctx);
	return(ok);
}

mp_ret_t mp_ieee80211_probe(mp_ieee80211_t *ctx, const char *ssid) {
	mp_ret_t ok;

	if(!ssid || ieee80211_enter(ctx, YES) != YES)
		return(FALSE);
	ok = ieee80211_probe(ctx, ssid);
	ieee80211_leave(ctx);
	return(ok);
}

mp_ret_t mp_ieee80211_poll(mp_ieee80211_t *ctx) {
	const unsigned char *mpdu = NULL;
	unsigned long length = 0;
	char ssid[MP_IEEE80211_SSID_MAX + 1];
	mp_ret_t ok;

	if(ieee80211_enter(ctx, YES) != YES)
		return(FALSE);
	if(ctx->frame->recv(ctx->frame, &mpdu, &length) != TRUE) {
		ieee80211_leave(ctx);
		return(FALSE);
	}
	ok = mp_ieee80211_ssid(mpdu, length, ssid, sizeof(ssid));
	if(ok == TRUE) {
		memcpy(ctx->ssid, ssid, sizeof(ctx->ssid));
		/* Address 2 is the transmitter. Address 3 is the BSSID, or
		 * broadcast when the frame is a wildcard probe request. */
		memcpy(ctx->transmitter, mpdu + 10, 6);
		memcpy(ctx->bssid, mpdu + 16, 6);
		ctx->heard++;
	}
	ctx->frame->recycle(ctx->frame);
	ieee80211_leave(ctx);
	return(ok);
}

const char *mp_ieee80211_heard_ssid(mp_ieee80211_t *ctx) {
	if(!ctx)
		return(NULL);
	return(ctx->ssid);
}

const unsigned char *mp_ieee80211_heard_bssid(mp_ieee80211_t *ctx) {
	if(!ctx)
		return(NULL);
	return(ctx->bssid);
}

const unsigned char *mp_ieee80211_heard_transmitter(mp_ieee80211_t *ctx) {
	if(!ctx)
		return(NULL);
	return(ctx->transmitter);
}

unsigned long mp_ieee80211_heard(mp_ieee80211_t *ctx) {
	if(!ctx)
		return(0);
	return(ctx->heard);
}

#endif

#endif
