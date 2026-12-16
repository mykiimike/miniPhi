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

#include <mp.h>

static void _mp_kernel_state_boot_set(void *user);
static void _mp_kernel_state_boot_unset(void *user);
static void _mp_kernel_state_boot_tick(void *user);

static void _mp_kernel_state_kpanic_set(void *user);
static void _mp_kernel_state_kpanic_unset(void *user);
static void _mp_kernel_state_kpanic_tick(void *user);

/**
@defgroup mpCommonKernel miniPhi base of the kernel

@ingroup mpCommon

@brief Provides logical base for an embedded kernel

@version 1.0.0

@author @htmlonly &copy; @endhtmlonly 2014
Michael Vergoz <mv@verman.fr>

@date 03 Feb 2015


@{
*/


void mp_kernel_init(mp_kernel_t *kernel, mp_kernel_onBoot_t onBoot, void *user) {

	/* initialize printk */
	mp_printk_unset();

	kernel->version = MP_KERNEL_VERSION;

	/* setup structure */
	kernel->onBoot = onBoot;
	kernel->onBootUser = user;

	/* media, then devices, before the arch publishes the radio */
#ifdef SUPPORT_COMMON_PHY
	mp_phy_init(kernel);
#endif
#ifdef SUPPORT_COMMON_DEVICE
	mp_device_init(kernel);
#endif

	/* initialize the machine */
	mp_machine_init(kernel);

	/* the clock runs: the governor can measure */
	mp_power_init(kernel);

	/* erase mem if necessary */
#ifdef SUPPORT_COMMON_MEM
	mp_mem_erase(kernel);
#endif

#ifdef SUPPORT_COMMON_KFLASH
	mp_kflash_init(kernel);
#endif

#ifdef SUPPORT_COMMON_COMMANDER
	mp_commander_init(kernel);
#endif

#ifdef SUPPORT_COMMON_DEVICE
	mp_list_init(&kernel->inputs);
#endif

	/* the system process exists before any task can attach to it */
#ifdef SUPPORT_COMMON_PROCESS
	mp_process_boot(kernel);
#endif
	mp_task_init(kernel, &kernel->tasks);

	/* the board names its glass; the module registers the touch */
#ifdef SUPPORT_COMMON_RESISTIVE
	mp_board_resistive(kernel);
#endif

	/* the board names its buttons; the module registers each one */
#ifdef SUPPORT_COMMON_BUTTON
	mp_board_button(kernel);
#endif

	/* the copy engine runs as a task */
#ifdef SUPPORT_COMMON_DMA
	mp_dma_init(kernel);
#endif

#ifdef SUPPORT_COMMON_CRYPTO_RNG
	mp_crypto_rng_start(kernel);
#endif

#ifdef SUPPORT_COMMON_USB
	mp_usb_start(kernel);
#endif

	/* initialize logical machine state */
	mp_state_init(kernel, &kernel->states);

	/* define KPANIC machine state */
	mp_state_define(
		&kernel->states,
		MP_KERNEL_KPANIC, "KPANIC", kernel,
		_mp_kernel_state_kpanic_set,
		_mp_kernel_state_kpanic_unset,
		_mp_kernel_state_kpanic_tick
	);

	/* define BOOT machine state */
	mp_state_define(
		&kernel->states,
		MP_KERNEL_BOOT, "BOOT", kernel,
		_mp_kernel_state_boot_set,
		_mp_kernel_state_boot_unset,
		_mp_kernel_state_boot_tick
	);

	mp_kernel_state(kernel, MP_KERNEL_BOOT);
}


void mp_kernel_fini(mp_kernel_t *kernel) {
#ifdef SUPPORT_COMMON_COMMANDER
	mp_commander_fini(kernel);
#endif

#ifdef SUPPORT_COMMON_CRYPTO_RNG
	mp_crypto_rng_stop();
#endif

#ifdef SUPPORT_COMMON_USB
	mp_usb_stop();
#endif

	/* terminate logical machine state */
	mp_state_fini(&kernel->states);

#ifdef SUPPORT_COMMON_DMA
	mp_dma_fini(kernel);
#endif

	/* close devices and unload drivers while tasks and pins still exist */
#ifdef SUPPORT_COMMON_DEVICE
	mp_device_fini(kernel);
#endif

	/* Retire callbacks before releasing their process storage. */
	mp_task_fini(&kernel->tasks);
#ifdef SUPPORT_COMMON_PROCESS
	mp_process_shutdown(kernel);
#endif

	/* terminate the machine */
	mp_machine_fini(kernel);
}


void mp_kernel_state(mp_kernel_t *kernel, char number) {
	mp_state_switch(&kernel->states, number);
}

void mp_kernel_loop(mp_kernel_t *kernel) {
	mp_task_tick_t taskRet;
#if MP_CPUS > 1
	mp_bool_t started = NO;
	mp_bool_t change;
#endif

	while(1) {
		/* execute tasks */
		taskRet = mp_task_tick(&kernel->tasks);
		if(taskRet == MP_TASK_WORKING) {
#if MP_CPUS > 1
			/* A state change brings drivers and screens up or down: no
			 * task runs alongside it, as on one core. */
			change = kernel->states.currentState != kernel->states.changeState ? YES : NO;
			if(change == YES)
				mp_task_cpus_hold();
			mp_state_tick(&kernel->states);
			if(change == YES)
				mp_task_cpus_release();

			/* the other cores join once the boot has handed over */
			if(started == NO && kernel->states.currentState != MP_KERNEL_BOOT &&
					kernel->states.currentState == kernel->states.changeState) {
				started = YES;
				if(mp_task_cpus_start(&kernel->tasks) > 1)
					mp_printk("SMP: %d cores", mp_task_cpus());
				else
					mp_printk("SMP: core 1 did not answer, running on core 0");
			}
#else
			/* execute machine state */
			mp_state_tick(&kernel->states);
#endif
		}
		/* pick the level, then sleep until a task is due or an interrupt wakes one */
		mp_power_schedule(kernel);
	}
}

/**@}*/

void mp_kernel_panic(mp_kernel_t *kernel, int error) {


}

static void _mp_kernel_state_boot_set(void *user) { }

static void _mp_kernel_state_boot_unset(void *user) { }

static void _mp_kernel_state_boot_tick(void *user) {
	mp_kernel_t *kernel = user;
	if(kernel->onBoot)
		kernel->onBoot(kernel->onBootUser);
}


static void _mp_kernel_state_kpanic_set(void *user) {


}

static void _mp_kernel_state_kpanic_unset(void *user) {


}

static void _mp_kernel_state_kpanic_tick(void *user) {


}
