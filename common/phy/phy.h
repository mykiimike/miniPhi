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

#ifndef _HAVE_MP_COMMON_PHY_H
	#define _HAVE_MP_COMMON_PHY_H

	#ifdef SUPPORT_COMMON_PHY

	/**
	 * One physical medium. RADIO tunes a carrier. ETHERNET sets a link
	 * speed. A callback left NULL is absent: the call returns FALSE.
	 * owner, opened, held and busy belong to the contract. The series
	 * publishes the face at boot. The device registry does not list it.
	 */
	typedef enum {
		MP_PHY_RADIO = 0,
		MP_PHY_ETHERNET,
	} mp_phy_kind_t;

	typedef struct mp_phy_s mp_phy_t;

	struct mp_phy_s {
		mp_phy_kind_t kind;
		mp_ret_t (*open)(mp_phy_t *phy);
		void (*close)(mp_phy_t *phy);
		mp_bool_t (*ready)(mp_phy_t *phy);
		/** NULL makes acquire return FALSE after open. Called when the contract grants the medium. */
		mp_ret_t (*hold)(mp_phy_t *phy);
		/** NULL skips the driver. Called when the contract returns the medium. */
		void (*release)(mp_phy_t *phy);
		/** Radio. NULL on an Ethernet PHY. Hertz and channel width in hertz. */
		mp_ret_t (*tune)(mp_phy_t *phy, unsigned long hz, unsigned long width);
		unsigned long hz, width;
		unsigned long hz_min, hz_max, width_min, width_max;
		/** Ethernet. NULL on a radio. duplex is 1 for full. */
		mp_ret_t (*link)(mp_phy_t *phy, unsigned long bps, int duplex);
		void *user;
		/** The caller that acquired the medium, or NULL. The contract writes this. */
		const void *owner;
		/** YES after a successful open, until close. The contract writes this. */
		mp_bool_t opened;
		/** YES while one caller holds the medium. The contract writes this. */
		mp_bool_t held;
		/** YES while a driver callback is running. The contract writes this. */
		mp_bool_t busy;
	};

	#ifndef MP_PHY_MAX
		/** media one firmware can list */
		#define MP_PHY_MAX 4
	#endif

	/** Clear the list. The kernel calls this before the machine. */
	void mp_phy_init(mp_kernel_t *kernel);
	/** Publish one medium. FALSE when the face is missing, already listed, or the list is full. */
	mp_ret_t mp_phy_add(mp_phy_t *phy);
	/** Drop one medium from the list. An active medium stays listed. */
	void mp_phy_del(mp_phy_t *phy);
	/** The first published medium, or NULL. */
	mp_phy_t *mp_phy(void);
	/** The first published radio, or NULL. */
	mp_phy_t *mp_phy_radio(void);
	/**
	 * Reserve the medium for owner, then open and hold it. Use a stable,
	 * unique instance pointer and serialize calls within that instance.
	 * FALSE when owner is NULL, the medium is already owned, a callback is
	 * in flight, or the driver refuses. Any failure rolls the reservation back.
	 */
	mp_ret_t mp_phy_acquire(mp_phy_t *phy, const void *owner);
	/** Release and close the medium. A caller that does not own it returns. */
	void mp_phy_release(mp_phy_t *phy, const void *owner);
	/** YES while reserved for owner, including during driver callbacks. */
	mp_bool_t mp_phy_owned(mp_phy_t *phy, const void *owner);
	/** Only the owner can query the driver while the medium is held. */
	mp_bool_t mp_phy_ready(mp_phy_t *phy, const void *owner);
	/**
	 * Set the carrier and the channel width, in hertz.
	 * FALSE when owner does not hold the PHY, a callback is in flight, the
	 * value is outside the published bounds, or the driver refuses.
	 * A radio whose tune is NULL returns FALSE.
	 */
	mp_ret_t mp_phy_tune(mp_phy_t *phy, const void *owner, unsigned long hz, unsigned long width);
	/** The carrier stored by the last tune, or 0. */
	unsigned long mp_phy_hz(mp_phy_t *phy);
	/** The width stored by the last tune, or 0. */
	unsigned long mp_phy_width(mp_phy_t *phy);
	/**
	 * Set the link speed. FALSE when owner does not hold the PHY, link is
	 * NULL, a callback is in flight, or the driver refuses.
	 * @param duplex 1 for full duplex
	 */
	mp_ret_t mp_phy_link(mp_phy_t *phy, const void *owner, unsigned long bps, int duplex);
	/**
	 * The arch bench of the radio, run once after the console when the
	 * board sets MP_ARCH_RF_TEST. The weak default does nothing.
	 */
	void mp_arch_rf_test(void);

	#endif

#endif
