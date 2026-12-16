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

/**
@defgroup mpArchESP32C6Wifi Wi-Fi

@ingroup mpArchESP32

One MP_DEVICE_WIFI for the on-chip radio. Registering it does not
start the station. start() takes the radio medium through IEEE 802.11.

@{
*/

#if defined(SUPPORT_ESP32_RF) && defined(SUPPORT_COMMON_DEVICE) && defined(SUPPORT_COMMON_IEEE80211) && defined(SUPPORT_COMMON_PHY)

mp_net_frame_t *mp_c6_mac_frame(void);

#define WIFI_HZ_DEFAULT  2437000000UL

static struct {
	mp_device_driver_t binding;
	mp_device_registry_t device;
	mp_device_wifi_t face;
	mp_ieee80211_t station;
	mp_bool_t live;
} _wifi;

static void _sync_state(mp_device_wifi_t *wifi) {
	mp_ieee80211_t *station = wifi->user;
	mp_task_lock_t key = mp_task_lock(MP_TASK_CEILING_KERNEL);

	wifi->up = station->up;
	wifi->hz = station->up == YES ? station->hz : 0;
	mp_task_unlock(key);
}

static mp_ret_t _start(mp_device_wifi_t *wifi, unsigned long hz) {
	if(!hz)
		hz = WIFI_HZ_DEFAULT;
	if(mp_ieee80211_start(wifi->user, mp_c6_mac_frame(), hz) != TRUE)
		return(FALSE);
	_sync_state(wifi);
	return(TRUE);
}

static mp_ret_t _stop(mp_device_wifi_t *wifi) {
	if(mp_ieee80211_stop(wifi->user) != TRUE)
		return(FALSE);
	_sync_state(wifi);
	return(TRUE);
}

static mp_ret_t _beacon(mp_device_wifi_t *wifi, const char *ssid) {
	return(mp_ieee80211_beacon(wifi->user, ssid));
}

static mp_ret_t _probe(mp_device_wifi_t *wifi, const char *ssid) {
	return(mp_ieee80211_probe(wifi->user, ssid));
}

static mp_ret_t _poll(mp_device_wifi_t *wifi) {
	return(mp_ieee80211_poll(wifi->user));
}

static const char *_heard_ssid(mp_device_wifi_t *wifi) {
	return(mp_ieee80211_heard_ssid(wifi->user));
}

static const unsigned char *_heard_bssid(mp_device_wifi_t *wifi) {
	return(mp_ieee80211_heard_bssid(wifi->user));
}

static const unsigned char *_heard_transmitter(mp_device_wifi_t *wifi) {
	return(mp_ieee80211_heard_transmitter(wifi->user));
}

static unsigned long _heard(mp_device_wifi_t *wifi) {
	return(mp_ieee80211_heard(wifi->user));
}

static mp_ret_t _cmd_start(mp_device_registry_t *device, const mp_device_value_t *value) {
	unsigned long hz;

	(void)device;
	if(!value || value->arg != MP_DEVICE_ARG_INT || value->as.integer < 2412 || value->as.integer > 2484)
		return(FALSE);
	hz = (unsigned long)value->as.integer * 1000000UL;
	return(_wifi.face.start(&_wifi.face, hz));
}

static mp_ret_t _cmd_start_get(mp_device_registry_t *device, mp_device_value_t *value) {
	(void)device;
	if(!value)
		return(FALSE);
	value->arg = MP_DEVICE_ARG_INT;
	value->as.integer = (long)(_wifi.face.hz / 1000000UL);
	return(TRUE);
}

static mp_ret_t _cmd_stop(mp_device_registry_t *device, const mp_device_value_t *value) {
	(void)device;
	(void)value;
	return(_wifi.face.stop(&_wifi.face));
}

static const mp_device_command_t _commands[] = {
	{ "start", "Start", MP_DEVICE_ARG_INT, 2412, 2484, NULL, "MHz", _cmd_start, _cmd_start_get },
	{ "stop", "Stop", MP_DEVICE_ARG_NONE, 0, 0, NULL, NULL, _cmd_stop, NULL },
	{ NULL, NULL, MP_DEVICE_ARG_NONE, 0, 0, NULL, NULL, NULL, NULL },
};

static const mp_device_driver_ops_t _ops = {
	"arch/c6/wifi", "ESP32-C6 Wi-Fi", "1.0.0",
	(unsigned int)(1u << MP_DEVICE_WIFI),
	NULL, NULL, NULL, NULL, NULL
};

void mp_c6_wifi(mp_kernel_t *kernel) {
	const char *serial;

	memset(&_wifi, 0, sizeof(_wifi));
	if(mp_net_frame_valid(mp_c6_mac_frame()) != YES)
		return;
	if(mp_device_driver_register(kernel, &_wifi.binding, &_ops, &_wifi, NULL) == FALSE)
		return;
	_wifi.face.start = _start;
	_wifi.face.stop = _stop;
	_wifi.face.beacon = _beacon;
	_wifi.face.probe = _probe;
	_wifi.face.poll = _poll;
	_wifi.face.heard_ssid = _heard_ssid;
	_wifi.face.heard_bssid = _heard_bssid;
	_wifi.face.heard_transmitter = _heard_transmitter;
	_wifi.face.heard = _heard;
	_wifi.face.user = &_wifi.station;
	serial = mp_machine_serial();
	if(!serial || !serial[0])
		serial = "c6";
	if(!mp_device_registry_register(&_wifi.binding, &_wifi.device, MP_DEVICE_WIFI, 0, &_wifi.face, "esp32c6", serial, NULL)) {
		mp_device_driver_unregister(kernel, &_wifi.binding);
		return;
	}
	_wifi.device.label = "Wi-Fi";
	_wifi.device.commands = _commands;
	_wifi.live = YES;
}

mp_device_wifi_t *mp_c6_wifi_face(void) {
	if(_wifi.live != YES)
		return(NULL);
	return(&_wifi.face);
}

void mp_c6_wifi_fini(mp_kernel_t *kernel) {
	if(_wifi.live != YES)
		return;
	_wifi.live = NO;
	if(_wifi.face.up == YES)
		_stop(&_wifi.face);
	mp_device_registry_unregister(&_wifi.device);
	mp_device_driver_unregister(kernel, &_wifi.binding);
}

#else

void mp_c6_wifi(mp_kernel_t *kernel) {
	(void)kernel;
}

void mp_c6_wifi_fini(mp_kernel_t *kernel) {
	(void)kernel;
}

#endif

/**@}*/
