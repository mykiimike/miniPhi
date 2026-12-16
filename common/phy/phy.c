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

#ifdef SUPPORT_COMMON_PHY

/**
 * PHY contract. The series fills an mp_phy_t and publishes it at boot.
 * One owner acquires the medium. The reservation is taken under the
 * kernel lock, then the driver callbacks run with the lock dropped.
 */

static mp_phy_t *_phy[MP_PHY_MAX];
static int _phy_n;

static mp_bool_t _mp_phy_active(mp_phy_t *phy) {
	if(phy->owner || phy->busy == YES || phy->opened == YES || phy->held == YES)
		return(YES);
	return(NO);
}

static void _mp_phy_idle(mp_phy_t *phy) {
	phy->owner = NULL;
	phy->opened = NO;
	phy->held = NO;
	phy->busy = NO;
	phy->hz = 0;
	phy->width = 0;
}

void mp_phy_init(mp_kernel_t *kernel) {
	int i;
	mp_task_lock_t key;

	(void)kernel;
	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	for(i = 0; i < MP_PHY_MAX; i++)
		_phy[i] = NULL;
	_phy_n = 0;
	mp_task_unlock(key);
}

mp_ret_t mp_phy_add(mp_phy_t *phy) {
	int i;
	mp_task_lock_t key;

	if(!phy || !phy->open || !phy->close)
		return(FALSE);
	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	for(i = 0; i < _phy_n; i++) {
		if(_phy[i] == phy) {
			mp_task_unlock(key);
			return(FALSE);
		}
	}
	if(_phy_n >= MP_PHY_MAX) {
		mp_task_unlock(key);
		return(FALSE);
	}
	_phy[_phy_n++] = phy;
	mp_task_unlock(key);
	return(TRUE);
}

void mp_phy_del(mp_phy_t *phy) {
	int i;
	int n;
	mp_task_lock_t key;

	if(!phy)
		return;
	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	for(i = 0; i < _phy_n; i++) {
		if(_phy[i] != phy)
			continue;
		/* An owned, opened or in-flight medium stays on the list. */
		if(_mp_phy_active(phy) == YES) {
			mp_task_unlock(key);
			return;
		}
		for(n = i; n + 1 < _phy_n; n++)
			_phy[n] = _phy[n + 1];
		_phy[--_phy_n] = NULL;
		mp_task_unlock(key);
		return;
	}
	mp_task_unlock(key);
}

mp_phy_t *mp_phy(void) {
	mp_phy_t *phy;
	mp_task_lock_t key;

	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	phy = (_phy_n < 1) ? NULL : _phy[0];
	mp_task_unlock(key);
	return(phy);
}

mp_phy_t *mp_phy_radio(void) {
	int i;
	mp_phy_t *phy;
	mp_task_lock_t key;

	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	phy = NULL;
	for(i = 0; i < _phy_n; i++) {
		if(_phy[i] && _phy[i]->kind == MP_PHY_RADIO) {
			phy = _phy[i];
			break;
		}
	}
	mp_task_unlock(key);
	return(phy);
}

mp_ret_t mp_phy_acquire(mp_phy_t *phy, const void *owner) {
	mp_ret_t (*open)(mp_phy_t *phy);
	mp_ret_t (*hold)(mp_phy_t *phy);
	void (*close)(mp_phy_t *phy);
	mp_task_lock_t key;

	if(!phy || !owner || !phy->open || !phy->close)
		return(FALSE);

	/* Reserve before any driver callback so a second caller cannot enter. */
	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	if(_mp_phy_active(phy) == YES) {
		mp_task_unlock(key);
		return(FALSE);
	}
	phy->owner = owner;
	phy->busy = YES;
	open = phy->open;
	hold = phy->hold;
	close = phy->close;
	mp_task_unlock(key);

	if(open(phy) != TRUE) {
		key = mp_task_lock(MP_TASK_CEILING_KERNEL);
		_mp_phy_idle(phy);
		mp_task_unlock(key);
		return(FALSE);
	}

	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	phy->opened = YES;
	mp_task_unlock(key);

	if(!hold || hold(phy) != TRUE) {
		close(phy);
		key = mp_task_lock(MP_TASK_CEILING_KERNEL);
		_mp_phy_idle(phy);
		mp_task_unlock(key);
		return(FALSE);
	}

	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	phy->held = YES;
	phy->busy = NO;
	mp_task_unlock(key);
	return(TRUE);
}

void mp_phy_release(mp_phy_t *phy, const void *owner) {
	void (*release)(mp_phy_t *phy);
	void (*close)(mp_phy_t *phy);
	mp_bool_t held;
	mp_task_lock_t key;

	if(!phy || !owner)
		return;

	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	if(phy->owner != owner || phy->busy == YES) {
		mp_task_unlock(key);
		return;
	}
	phy->busy = YES;
	held = phy->held;
	release = phy->release;
	close = phy->close;
	mp_task_unlock(key);

	if(held == YES && release)
		release(phy);
	if(close)
		close(phy);

	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	_mp_phy_idle(phy);
	mp_task_unlock(key);
}

mp_bool_t mp_phy_owned(mp_phy_t *phy, const void *owner) {
	mp_bool_t owned;
	mp_task_lock_t key;

	if(!phy || !owner)
		return(NO);
	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	owned = (phy->owner == owner) ? YES : NO;
	mp_task_unlock(key);
	return(owned);
}

mp_bool_t mp_phy_ready(mp_phy_t *phy, const void *owner) {
	mp_bool_t (*ready)(mp_phy_t *phy);
	mp_bool_t state;
	mp_task_lock_t key;

	if(!phy || !owner || !phy->ready)
		return(NO);
	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	if(phy->owner != owner || phy->busy == YES || phy->held != YES) {
		mp_task_unlock(key);
		return(NO);
	}
	phy->busy = YES;
	ready = phy->ready;
	mp_task_unlock(key);

	state = ready(phy);

	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	phy->busy = NO;
	mp_task_unlock(key);
	return(state);
}

mp_ret_t mp_phy_tune(mp_phy_t *phy, const void *owner, unsigned long hz, unsigned long width) {
	mp_ret_t (*tune)(mp_phy_t *phy, unsigned long hz, unsigned long width);
	mp_ret_t ok;
	mp_task_lock_t key;

	if(!phy || !owner)
		return(FALSE);

	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	if(phy->owner != owner || phy->busy == YES || phy->held != YES || !phy->tune) {
		mp_task_unlock(key);
		return(FALSE);
	}
	if(hz < phy->hz_min || hz > phy->hz_max || width < phy->width_min || width > phy->width_max) {
		mp_task_unlock(key);
		return(FALSE);
	}
	phy->busy = YES;
	tune = phy->tune;
	mp_task_unlock(key);

	ok = tune(phy, hz, width);

	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	if(ok == TRUE) {
		phy->hz = hz;
		phy->width = width;
	}
	phy->busy = NO;
	mp_task_unlock(key);
	return(ok);
}

unsigned long mp_phy_hz(mp_phy_t *phy) {
	unsigned long hz;
	mp_task_lock_t key;

	if(!phy)
		return(0);
	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	hz = phy->hz;
	mp_task_unlock(key);
	return(hz);
}

unsigned long mp_phy_width(mp_phy_t *phy) {
	unsigned long width;
	mp_task_lock_t key;

	if(!phy)
		return(0);
	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	width = phy->width;
	mp_task_unlock(key);
	return(width);
}

mp_ret_t mp_phy_link(mp_phy_t *phy, const void *owner, unsigned long bps, int duplex) {
	mp_ret_t (*link)(mp_phy_t *phy, unsigned long bps, int duplex);
	mp_ret_t ok;
	mp_task_lock_t key;

	if(!phy || !owner)
		return(FALSE);

	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	if(phy->owner != owner || phy->busy == YES || phy->held != YES || !phy->link) {
		mp_task_unlock(key);
		return(FALSE);
	}
	phy->busy = YES;
	link = phy->link;
	mp_task_unlock(key);

	ok = link(phy, bps, duplex);

	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	phy->busy = NO;
	mp_task_unlock(key);
	return(ok);
}

void __attribute__((weak)) mp_arch_rf_test(void) {
}

#endif
