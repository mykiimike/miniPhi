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

/* Host pthread harness for crypto concurrency tests. Not firmware.
 * Include once, after <mp.h>, in one translation unit. Define
 * MP_SMP_NO_CPU before this include to keep your own mp_cpu_* stubs.
 * Thread i of smp_run is cpu (i % MP_CPUS): a distinct id while nthreads
 * is at most MP_CPUS, then a reused id so it stays inside MP_CPUS arrays. */

#ifndef _MP_TEST_SMP_H
#define _MP_TEST_SMP_H

#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>

#ifndef MP_CPUS
#error define MP_CPUS before including crypto/smp.h
#endif

#if !defined(MP_SMP_NO_CPU) && (MP_CPUS > 1)
static __thread int _smp_cpu;

int mp_cpu_id(void) {
	return(_smp_cpu);
}

mp_bool_t mp_cpu_start(int cpu, void (*entry)(void)) {
	(void)cpu;
	(void)entry;
	return(NO);
}

void mp_cpu_kick(int cpu) {
	(void)cpu;
}

void mp_cpu_pend(int cpu) {
	(void)cpu;
}

void mp_cpu_idle(void) {
}
#endif

static unsigned _smp_now;
static unsigned _smp_peak;

__attribute__((unused))
static void smp_enter(void) {
	unsigned n, m;

	n = __atomic_add_fetch(&_smp_now, 1u, __ATOMIC_SEQ_CST);
	m = __atomic_load_n(&_smp_peak, __ATOMIC_RELAXED);
	while(n > m && !__atomic_compare_exchange_n(&_smp_peak, &m, n, 0,
			__ATOMIC_RELAXED, __ATOMIC_RELAXED))
		;
}

__attribute__((unused))
static void smp_leave(void) {
	__atomic_sub_fetch(&_smp_now, 1u, __ATOMIC_SEQ_CST);
}

__attribute__((unused))
static unsigned smp_max(void) {
	return(__atomic_load_n(&_smp_peak, __ATOMIC_RELAXED));
}

typedef struct {
	void *(*fn)(void *);
	void *arg;
	int cpu;
} _smp_job;

__attribute__((unused))
static void *_smp_start(void *raw) {
	_smp_job *job = raw;

#if !defined(MP_SMP_NO_CPU) && (MP_CPUS > 1)
	_smp_cpu = job->cpu;
#endif
	return(job->fn(job->arg));
}

/* 0 when every thread started and joined. */
__attribute__((unused))
static int smp_run(int nthreads, void *(*fn)(void *), void *args[]) {
	pthread_t *th;
	_smp_job *job;
	int i, n, rc;

	if(nthreads < 0)
		return(1);
	if(nthreads == 0)
		return(0);
	th = calloc((size_t)nthreads, sizeof(*th));
	job = calloc((size_t)nthreads, sizeof(*job));
	if(!th || !job) {
		free(th);
		free(job);
		return(1);
	}
	rc = 0;
	n = 0;
	for(i = 0; i < nthreads; i++) {
		job[i].fn = fn;
		job[i].arg = args ? args[i] : NULL;
		job[i].cpu = i % MP_CPUS;
		if(pthread_create(&th[i], NULL, _smp_start, &job[i]) != 0) {
			rc = 1;
			break;
		}
		n++;
	}
	for(i = 0; i < n; i++) {
		if(pthread_join(th[i], NULL) != 0)
			rc = 1;
	}
	free(th);
	free(job);
	return(rc);
}

static void _smp_alarm(int sig) {
	static const char msg[] = "smp: deadlock watchdog\n";

	(void)sig;
	(void)write(2, msg, sizeof(msg) - 1);
	_exit(2);
}

__attribute__((unused))
static void smp_watchdog(unsigned seconds) {
	signal(SIGALRM, _smp_alarm);
	alarm(seconds);
}

#endif
