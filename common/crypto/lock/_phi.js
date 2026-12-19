export const phi = {
	kind: "module",
	name: "CRYPTO_LOCK",
	label: "Crypto lock",
	description: "Crypto locks. mp_crypto_pool_take() hands one of N workspaces of a module to a caller, so N operations of that module run on different cores at once; with every slot held on other cores the caller waits, it is never refused. A pool of one is the old single lock. MP_CRYPTO_POOL() declares one. Pools are taken in a fixed order, module then curve then bignum then RNG then hardware engine, so two cores cannot hold them crosswise. mp_crypto_engine_lock() is the innermost, for the arch engines. mp_crypto_lock() is the legacy global lock, outermost. On one core the holder's ceiling already keeps every other crypto caller off, so nothing waits there. Each lock is recursive, so a public operation may call another and RSA key generation may call the prime test. MP_CRYPTO_LOCK_CEILING is the highest priority of any task that uses crypto. The holder runs at that priority, so a task above it is not blocked. It defaults to the kernel ceiling. With more than one core the owner is the task: a different task waits, and the boost does not hold the scheduler mutex. A task whose base priority is already above the ceiling is noticed once and that call is held at the kernel ceiling. On one core the boost is mp_task_lock of that ceiling. The cooperative and priority schedulers do not preempt, so the boost compiles to nothing and the callback keeps the core. An interrupt must not take it. Not a crypto class of its own.",
	sca: { status: "none", note: "no secret" },
	define: "SUPPORT_COMMON_CRYPTO_LOCK",
	sources: ["lock.c"],
	headers: ["lock.h"],
	tests: ["test/lock.c", "test/ceiling.c", "test/smp.c", "test/pool.c"],
	settings: [
		/* 7 is the top of MP_TASK_PRIORITIES (2..8). mp_task_lock clamps a
		 * ceiling at or above the priority count, so 7 is the kernel ceiling
		 * until a board sets a lower priority. */
		{
			name: "MP_CRYPTO_LOCK_CEILING",
			label: "highest priority of any task that uses crypto; tasks above it are not blocked by a crypto operation",
			description: "highest priority of any task that uses crypto; tasks above it are not blocked. A task above it that calls crypto is noticed once and that call uses the kernel ceiling",
			type: "number",
			default: 7,
			min: 0,
			max: 7,
		},
	],
	headerDir: "crypto",
}
