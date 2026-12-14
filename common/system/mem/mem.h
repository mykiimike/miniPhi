/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * miniPhi - RTOS                                                          *
 * Copyright (C) 2014  Michael VERGOZ                                      *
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

#ifndef _HAVE_MEM_H
	#define _HAVE_MEM_H

	#ifdef SUPPORT_COMMON_MEM

		#include <stdint.h>

		typedef struct mp_mem_chunk_s mp_mem_chunk_t;

		/*
		 * the canary right after the data tells a handed out chunk from a free one;
		 * it is stored mixed with the chunk address and the key mp_mem_rekey() draws
		 */
		#define MEM_CANARY_USED 0xdeadbeefUL
		#define MEM_CANARY_FREE 0xfeedfaceUL

		struct mp_mem_chunk_s {
			unsigned char data[MP_MEM_CHUNK];
			unsigned long canary;

			/*
			 * next is the free-list link, masked with the key, and is only
			 * meaningful while the chunk is free. With process ownership the
			 * same word holds the owner while the chunk is handed out.
			 */
			union {
				uintptr_t next;
				#ifdef SUPPORT_COMMON_PROCESS
					const void *owner;
				#endif
			};
		};

		/* every byte of MP_MEM_SIZE that holds a whole chunk is used */
		#define MP_MEM_CHUNKS ((int)(MP_MEM_SIZE / sizeof(mp_mem_chunk_t)))

		/**
		 * used is the chunks handed out now, total how many mp_mem_erase()
		 * prepared, peak the most ever handed out since the last erase, and
		 * corruptions how many bad chunks were caught since the last erase.
		 */
		typedef struct {
			int used;
			int total;
			int peak;
			int corruptions;
		} mp_mem_state_t;

		mp_ret_t mp_mem_erase(mp_kernel_t *kernel);
		void *mp_mem_alloc(mp_kernel_t *kernel, int size);
		void mp_mem_free(mp_kernel_t *kernel, void *ptr);
		void mp_mem_state(mp_mem_state_t *state);
		mp_ret_t mp_mem_rekey(mp_kernel_t *kernel);

		#ifdef SUPPORT_COMMON_PROCESS
			void *mp_mem_alloc_owned(mp_kernel_t *kernel, int size, const void *owner);
			mp_ret_t mp_mem_free_owned(mp_kernel_t *kernel, void *ptr, const void *owner);
			void mp_mem_release_owner(mp_kernel_t *kernel, const void *owner);
		#endif
	#endif

#endif
