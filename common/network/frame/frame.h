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

#ifndef _HAVE_MP_COMMON_FRAME_H
	#define _HAVE_MP_COMMON_FRAME_H

	#ifdef SUPPORT_COMMON_FRAME

	/**
	 * One MAC instance that sends and receives frames on one PHY.
	 * The series fills the face, including phy, and keeps the instance.
	 * There is no global registry: a protocol holds the mp_net_frame_t
	 * it was given. up() expects that PHY already open, held and tuned.
	 * owner is the caller that brings the MAC up. recv() returns the
	 * MPDU, not a DMA header.
	 */
	typedef struct mp_net_frame_s mp_net_frame_t;

	struct mp_net_frame_s {
		mp_phy_t *phy;
		mp_ret_t (*up)(mp_net_frame_t *frame, const void *owner);
		void (*down)(mp_net_frame_t *frame);
		mp_ret_t (*rx)(mp_net_frame_t *frame);
		const unsigned char *(*addr)(mp_net_frame_t *frame);
		mp_ret_t (*tx)(mp_net_frame_t *frame, const unsigned char *mpdu, unsigned long length);
		mp_ret_t (*recv)(mp_net_frame_t *frame, const unsigned char **mpdu, unsigned long *length);
		mp_ret_t (*recycle)(mp_net_frame_t *frame);
		void *user;
	};

	/**
	 * YES when phy and every mandatory callback are set: up, down, rx,
	 * addr, tx, recv and recycle. user may stay NULL.
	 */
	mp_bool_t mp_net_frame_valid(mp_net_frame_t *frame);

	#endif

#endif
