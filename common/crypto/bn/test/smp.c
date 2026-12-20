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

/* Three cores, two bignum scratches. Each thread repeats modexp, modinv,
 * gcd, a prime test and division on its own inputs, and a shared known
 * answer. Results must match the single-thread reference. Not firmware. */

#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdint.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 3
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_BN
#define MP_CRYPTO_BN_SLOTS 2
#define MP_CRYPTO_BN_TEST

#include <mp.h>

static inline void mp_interrupt_enable(void) { }

#include "../../lock/lock.h"
#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#include "../../lock/lock.c"
#include "../bn.h"
#include "../bn.c"
#include <crypto/smp.h>

#define NW 4
#define THREADS 3
#define ROUNDS 80

struct job {
	uint32_t mod[NW];
	uint32_t base[NW];
	uint32_t exp[NW];
	uint32_t ga[NW];
	uint32_t gb[NW];
	uint32_t num[NW * 2];
	uint32_t den[NW];
	uint32_t div;
	uint32_t prime[1];
};

struct out {
	uint32_t exp[NW];
	uint32_t inv[NW];
	uint32_t gcd[NW];
	uint32_t mod[NW];
	uint32_t quo[NW * 2];
	uint32_t rem;
	uint32_t known;
	uint32_t kgcd;
	uint32_t kquo;
	uint32_t krem;
	mp_bool_t prime;
	mp_ret_t inv_ok;
};

static struct job jobs[THREADS];
static struct out ref[THREADS];
static int busy[MP_CRYPTO_BN_SLOTS];
static int failed;
static mp_kernel_t kernel;
static mp_task_handler_t hdl;
static __thread int held_slot;
static __thread int holding;

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

static void expect(int cond, const char *msg) {
	if(cond)
		return;
	if(__atomic_add_fetch(&failed, 1, __ATOMIC_RELAXED) <= 16)
		fprintf(stderr, "smp: %s\n", msg);
}

static int same(const uint32_t *a, const uint32_t *b, int n) {
	return(memcmp(a, b, (size_t)n * sizeof(uint32_t)) == 0);
}

static void fill_zero(void *user, uint8_t *dst, unsigned int len) {
	(void)user;
	memset(dst, 0, len);
}

static void note_take(void) {
	int slot, i, owners;

	slot = mp_crypto_pool_mine(&_bn_pool);
	expect(slot >= 0 && slot < MP_CRYPTO_BN_SLOTS, "slot");
	if(slot < 0 || slot >= MP_CRYPTO_BN_SLOTS)
		return;
	held_slot = slot;
	expect(_bn_pool_slots[slot].depth == 1, "depth");
	if(__atomic_exchange_n(&busy[slot], 1, __ATOMIC_SEQ_CST) != 0) {
		expect(0, "slot shared");
		return;
	}
	holding = 1;
	smp_enter();
	owners = 0;
	for(i = 0; i < MP_CRYPTO_BN_SLOTS; i++) {
		if(__atomic_load_n(&_bn_pool_slots[i].owner, __ATOMIC_RELAXED) != NULL)
			owners++;
	}
	expect(owners >= 1 && owners <= MP_CRYPTO_BN_SLOTS, "owners");
}

static void note_drop(void) {
	if(!holding)
		return;
	smp_leave();
	__atomic_store_n(&busy[held_slot], 0, __ATOMIC_SEQ_CST);
	holding = 0;
}

static void once(const struct job *in, struct out *o) {
	mp_crypto_lock_t key;
	uint32_t m[1], b[1], e[1], r[1], g[1], a[1], bb[1], q[1], num[1];
	volatile unsigned spin;

	memset(o, 0, sizeof(*o));
	key = mp_crypto_bn_enter();
	note_take();
	mp_crypto_bn_modexp(o->exp, in->base, in->exp, NW, in->mod, NW);
	o->inv_ok = mp_crypto_bn_modinv(o->inv, in->base, in->mod, NW);
	mp_crypto_bn_gcd(o->gcd, in->ga, in->gb, NW);
	mp_crypto_bn_mod(o->mod, in->num, NW * 2, in->den, NW);
	o->rem = mp_crypto_bn_div_u32(o->quo, in->num, NW * 2, in->div);
	o->prime = mp_crypto_bn_prime(in->prime, 1, 1, fill_zero, NULL);
	m[0] = 65537u;
	b[0] = 3;
	e[0] = 5;
	mp_crypto_bn_modexp(r, b, e, 1, m, 1);
	o->known = r[0];
	a[0] = 15;
	bb[0] = 25;
	mp_crypto_bn_gcd(g, a, bb, 1);
	o->kgcd = g[0];
	num[0] = 100;
	o->krem = mp_crypto_bn_div_u32(q, num, 1, 7);
	o->kquo = q[0];
	for(spin = 0; spin < 300; spin++)
		;
	note_drop();
	mp_crypto_bn_leave(key);
}

static void *worker(void *arg) {
	int id = (int)(intptr_t)arg;
	int i;
	struct out got;

	for(i = 0; i < ROUNDS; i++) {
		once(&jobs[id], &got);
		expect(same(got.exp, ref[id].exp, NW), "modexp");
		expect(got.inv_ok == ref[id].inv_ok && same(got.inv, ref[id].inv, NW), "modinv");
		expect(same(got.gcd, ref[id].gcd, NW), "gcd");
		expect(same(got.mod, ref[id].mod, NW), "mod");
		expect(got.rem == ref[id].rem && same(got.quo, ref[id].quo, NW * 2), "div");
		expect(got.prime == ref[id].prime, "prime");
		expect(got.known == 243u, "3^5 mod 65537");
		expect(got.kgcd == 5u, "gcd(15,25)");
		expect(got.krem == 2u && got.kquo == 14u, "100/7");
	}
	return(NULL);
}

static void setup(void) {
	static const uint32_t mods[THREADS] = { 65537u, 65521u, 65519u };
	static const uint32_t bases[THREADS] = { 3u, 5u, 9u };
	static const uint32_t exps[THREADS] = { 5u, 7u, 11u };
	static const uint32_t primes[THREADS] = { 65537u, 9u, 5u };
	static const uint32_t divs[THREADS] = { 7u, 11u, 13u };
	int t, i;

	for(t = 0; t < THREADS; t++) {
		memset(&jobs[t], 0, sizeof(jobs[t]));
		jobs[t].mod[0] = mods[t];
		jobs[t].base[0] = bases[t];
		jobs[t].exp[0] = exps[t];
		jobs[t].ga[0] = (uint32_t)(t + 1) * 6u;
		jobs[t].gb[0] = (uint32_t)(t + 1) * 15u;
		jobs[t].den[0] = mods[t];
		jobs[t].div = divs[t];
		jobs[t].prime[0] = primes[t];
		for(i = 0; i < NW * 2; i++)
			jobs[t].num[i] = 0x10001u * (uint32_t)(t + 1) + (uint32_t)i * 0x01000193u;
	}
}

int main(void) {
	static const mp_bool_t prime_yes[THREADS] = { YES, NO, YES };
	void *args[THREADS];
	int i;

	smp_watchdog(30);
	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &hdl);
	setup();
	for(i = 0; i < THREADS; i++) {
		once(&jobs[i], &ref[i]);
		expect(ref[i].prime == prime_yes[i], "prime class");
		expect(ref[i].inv_ok == TRUE, "inverse exists");
		expect(ref[i].known == 243u, "reference 3^5");
		args[i] = (void *)(intptr_t)i;
	}
	expect(ref[0].exp[0] == 243u && ref[0].exp[1] == 0, "3^5 at width 4");
	expect(ref[0].inv[0] == 21846u && ref[0].inv[1] == 0, "inv of 3");
	expect(ref[0].gcd[0] == 3u && ref[1].gcd[0] == 6u && ref[2].gcd[0] == 9u, "scaled gcd");
	if(failed)
		return(1);
	if(smp_run(THREADS, worker, args) != 0) {
		fprintf(stderr, "smp: thread\n");
		return(1);
	}
	expect(smp_max() <= (unsigned)MP_CRYPTO_BN_SLOTS, "too many holders");
	expect(smp_max() == (unsigned)MP_CRYPTO_BN_SLOTS, "both slots used");
	expect(mp_crypto_bn_noslot == 0, "caller held no slot");
	expect(_bn_pool_slots[0].depth == 0 && _bn_pool_slots[1].depth == 0, "pool drained");
	expect(_bn_pool_slots[0].owner == NULL && _bn_pool_slots[1].owner == NULL, "owners clear");
	for(i = 0; i < MP_CPUS; i++)
		expect(mp_task_sched_runpri(i) == 0, "priority restored");
	if(!failed)
		printf("bn smp: rounds %d holders %u of %d\n", ROUNDS, smp_max(), MP_CRYPTO_BN_SLOTS);
	return(failed ? 1 : 0);
}
