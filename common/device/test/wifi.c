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

/* Host test of the Wi-Fi contract. Not linked into the firmware. */

#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_DEVICE
#include "../addr.c"
#include "../driver.c"
#include "../registry.c"
#include "../subscribe.c"
#include "../measure.c"
#include "../wifi.c"
#include "../device.c"

static int failed;
static int starts;
static int stops;
static mp_device_wifi_t face;
static char ssid[MP_DEVICE_WIFI_SSID_MAX + 1];
static unsigned char bssid[6];
static unsigned char transmitter[6];
static unsigned long heard;

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

static void expect(int cond, const char *msg) {
	if(cond)
		return;
	failed++;
	fprintf(stderr, "fail: %s\n", msg);
}

static mp_ret_t _start(mp_device_wifi_t *wifi, unsigned long hz) {
	if(!wifi || !hz)
		return(FALSE);
	starts++;
	wifi->up = YES;
	wifi->hz = hz;
	return(TRUE);
}

static mp_ret_t _stop(mp_device_wifi_t *wifi) {
	if(!wifi)
		return(FALSE);
	stops++;
	wifi->up = NO;
	wifi->hz = 0;
	return(TRUE);
}

static mp_ret_t _beacon(mp_device_wifi_t *wifi, const char *name) {
	if(!wifi || wifi->up != YES || !name)
		return(FALSE);
	strncpy(ssid, name, MP_DEVICE_WIFI_SSID_MAX);
	ssid[MP_DEVICE_WIFI_SSID_MAX] = 0;
	return(TRUE);
}

static mp_ret_t _probe(mp_device_wifi_t *wifi, const char *name) {
	return(_beacon(wifi, name));
}

static mp_ret_t _poll(mp_device_wifi_t *wifi) {
	if(!wifi || wifi->up != YES)
		return(FALSE);
	heard++;
	return(TRUE);
}

static const char *_heard_ssid(mp_device_wifi_t *wifi) {
	(void)wifi;
	return(ssid);
}

static const unsigned char *_heard_bssid(mp_device_wifi_t *wifi) {
	(void)wifi;
	return(bssid);
}

static const unsigned char *_heard_transmitter(mp_device_wifi_t *wifi) {
	(void)wifi;
	return(transmitter);
}

static unsigned long _heard(mp_device_wifi_t *wifi) {
	(void)wifi;
	return(heard);
}

static mp_ret_t _load(mp_kernel_t *kernel, mp_device_driver_t *driver, void *self, mp_options_t *options) {
	mp_device_registry_t *device = self;

	(void)kernel;
	(void)options;
	memset(&face, 0, sizeof(face));
	face.start = _start;
	face.stop = _stop;
	face.beacon = _beacon;
	face.probe = _probe;
	face.poll = _poll;
	face.heard_ssid = _heard_ssid;
	face.heard_bssid = _heard_bssid;
	face.heard_transmitter = _heard_transmitter;
	face.heard = _heard;
	face.user = &face;
	if(!mp_device_registry_register(driver, device, MP_DEVICE_WIFI, 0, &face, "esp32c6", "radio", NULL))
		return(FALSE);
	device->label = "Wi-Fi";
	return(TRUE);
}

static const mp_device_driver_ops_t wifiOps = {
	"arch/c6/wifi", "Wi-Fi", "1.0.0",
	(unsigned int)(1u << MP_DEVICE_WIFI),
	_load, NULL, NULL, NULL, NULL
};

int main(void) {
	mp_kernel_t kernel;
	mp_device_driver_t driver;
	mp_device_registry_t dev;
	mp_device_subscribe_t a, b;
	mp_device_wifi_t *wifi;

	memset(&kernel, 0, sizeof(kernel));
	memset(&driver, 0, sizeof(driver));
	memset(&dev, 0, sizeof(dev));
	memset(&a, 0, sizeof(a));
	memset(&b, 0, sizeof(b));
	memset(ssid, 0, sizeof(ssid));
	memset(bssid, 0, sizeof(bssid));
	memset(transmitter, 0, sizeof(transmitter));
	bssid[0] = 0x10;
	bssid[5] = 0x01;
	transmitter[0] = 0xaa;
	transmitter[5] = 0x02;
	mp_device_init(&kernel);

	expect(mp_device_measure_class(MP_DEVICE_WIFI) == NO, "wifi is not a measure");
	expect(mp_device_driver_register(&kernel, &driver, &wifiOps, &dev, NULL) == TRUE, "load");
	expect(mp_device_registry_find(&kernel, MP_DEVICE_WIFI, 0) == &dev, "wifi registered");
	expect(strcmp(dev.address, "wifi0.esp32c6.radio") == 0, "wifi address");

	wifi = mp_device_wifi(&dev, &a);
	expect(wifi == &face, "subscribe returns the station");
	expect(mp_device_wifi(&dev, &b) == &face, "wifi is shared");
	expect(wifi->up != YES, "boot leaves the station down");
	expect(wifi->start(wifi, 2437000000UL) == TRUE, "start");
	expect(starts == 1 && wifi->up == YES && wifi->hz == 2437000000UL, "started");
	expect(wifi->beacon(wifi, "miniPhi") == TRUE, "beacon");
	expect(strcmp(wifi->heard_ssid(wifi), "miniPhi") == 0, "ssid");
	expect(wifi->poll(wifi) == TRUE && wifi->heard(wifi) == 1, "poll");
	expect(wifi->heard_bssid(wifi)[0] == 0x10 && wifi->heard_bssid(wifi)[5] == 0x01, "bssid is address 3");
	expect(wifi->heard_transmitter(wifi)[0] == 0xaa && wifi->heard_transmitter(wifi)[5] == 0x02, "transmitter is address 2");
	expect(memcmp(wifi->heard_bssid(wifi), wifi->heard_transmitter(wifi), 6) != 0, "bssid and transmitter differ");
	/* A probe request leaves address 3 as broadcast; address 2 stays the sender. */
	memset(bssid, 0xff, sizeof(bssid));
	expect(wifi->heard_bssid(wifi)[0] == 0xff && wifi->heard_bssid(wifi)[5] == 0xff, "broadcast bssid");
	expect(wifi->heard_transmitter(wifi)[0] == 0xaa, "transmitter stays the sender");
	expect(wifi->stop(wifi) == TRUE, "stop");
	expect(stops == 1 && wifi->up != YES && wifi->hz == 0, "stopped");
	expect(wifi->beacon(wifi, "miniPhi") == FALSE, "beacon while down");

	mp_device_fini(&kernel);
	if(failed) {
		fprintf(stderr, "%d failed\n", failed);
		return(1);
	}
	printf("ok\n");
	return(0);
}
