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

#ifndef _HAVE_MP_COMMON_IEEE80211_H
	#define _HAVE_MP_COMMON_IEEE80211_H

	#ifdef SUPPORT_COMMON_IEEE80211

	#define MP_IEEE80211_SSID_MAX 32

	/** YES when the last four bytes are the IEEE CRC-32 of the rest. */
	mp_bool_t mp_ieee80211_fcs_ok(const unsigned char *mpdu, unsigned long length);
	/**
	 * Copy the SSID information element of a management frame.
	 * ssid is NUL-terminated and the unused tail is zero. FALSE when the
	 * FCS fails or no SSID is present.
	 */
	mp_ret_t mp_ieee80211_ssid(const unsigned char *mpdu, unsigned long length,
		char *ssid, unsigned long ssid_max);

	/**
	 * Caller-owned IEEE 802.11 station. Zero-initialise before the first
	 * start(). up and hz describe the live carrier. frame is the MAC
	 * start() took. The remaining fields belong to the contract.
	 */
	typedef struct mp_ieee80211_s mp_ieee80211_t;

	struct mp_ieee80211_s {
		mp_bool_t up;
		unsigned long hz;
		mp_net_frame_t *frame;
		mp_phy_t *phy;
		mp_bool_t acquired;
		mp_bool_t mac;
		mp_bool_t busy;
		unsigned long heard;
		char ssid[MP_IEEE80211_SSID_MAX + 1];
		unsigned char bssid[6];
		unsigned char transmitter[6];
	};

	/**
	 * Acquire frame->phy for ctx, tune an exact 2.4 GHz channel at 20 MHz,
	 * bring the MAC up with ctx as owner and arm reception. The same frame
	 * and hz while up is idempotent. A different frame or hz while up is
	 * refused. Boot does not call this.
	 */
	mp_ret_t mp_ieee80211_start(mp_ieee80211_t *ctx, mp_net_frame_t *frame, unsigned long hz);
	/**
	 * Shut down the MAC before releasing the PHY. FALSE while another
	 * operation is in progress. Last reception survives until next start.
	 */
	mp_ret_t mp_ieee80211_stop(mp_ieee80211_t *ctx);
	/** Send one beacon whose SSID is ssid, on the carrier start() tuned. */
	mp_ret_t mp_ieee80211_beacon(mp_ieee80211_t *ctx, const char *ssid);
	/** Send one probe request whose SSID is ssid, on the carrier start() tuned. */
	mp_ret_t mp_ieee80211_probe(mp_ieee80211_t *ctx, const char *ssid);
	/**
	 * Take one received MPDU, keep it when the FCS is good and an SSID
	 * is present, then recycle the descriptor. TRUE when a new SSID was kept.
	 */
	mp_ret_t mp_ieee80211_poll(mp_ieee80211_t *ctx);
	const char *mp_ieee80211_heard_ssid(mp_ieee80211_t *ctx);
	/** Address 3 of the last kept frame. Broadcast on a wildcard probe. */
	const unsigned char *mp_ieee80211_heard_bssid(mp_ieee80211_t *ctx);
	/** Address 2 of the last kept frame. */
	const unsigned char *mp_ieee80211_heard_transmitter(mp_ieee80211_t *ctx);
	unsigned long mp_ieee80211_heard(mp_ieee80211_t *ctx);

	#endif

#endif
