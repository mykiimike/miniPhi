/* Host helpers for the secret-taint harnesses. Not part of the firmware.
 * A secret is marked uninitialised with __msan_allocated_memory. A published
 * output is __msan_unpoison'd only after the primitive returns. ct_use keeps
 * a buffer live without branching on it. */

#ifndef CTTAINT_HARNESS_H
#define CTTAINT_HARNESS_H

#include <sanitizer/msan_interface.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

__attribute__((unused))
static void ct_poison(void *p, size_t n) {
	if(n)
		__msan_allocated_memory(p, n);
}

__attribute__((unused))
static void ct_public(void *p, size_t n) {
	if(n)
		__msan_unpoison(p, n);
}

__attribute__((unused))
static void ct_set(uint8_t *p, size_t n, uint8_t v) {
	memset(p, v, n);
	ct_public(p, n);
}

/* optnone: -O2 must not turn this into a compare of the secret. */
static volatile uint8_t ct_sink_byte;

__attribute__((unused, noinline, optnone))
static void ct_use(const void *p, size_t n) {
	const uint8_t *b = p;
	size_t i;
	uint8_t acc = 0;

	for(i = 0; i < n; i++)
		acc |= b[i];
	ct_sink_byte = acc;
}

#endif
