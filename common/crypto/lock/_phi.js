export const phi = {
	kind: "module",
	name: "LOCK",
	label: "Crypto lock",
	description: "One asymmetric operation at a time. The bignum scratch and the signature and KEM scratch stay in the modules; this lock is what admits a single caller. It is recursive, so a public operation may call another and RSA key generation may call the prime test. MP_CRYPTO_LOCK_CEILING is the highest priority of any task that uses crypto. The holder runs at that priority, so a task above it is not blocked. It defaults to the kernel ceiling. With more than one core the owner is the task: a different task waits, and the boost does not hold the scheduler mutex. A task whose base priority is already above the ceiling is noticed once and that call is held at the kernel ceiling. On one core the boost is mp_task_lock of that ceiling. The cooperative and priority schedulers do not preempt, so the boost compiles to nothing and the callback keeps the core. An interrupt must not take it. Not a crypto class of its own.",
	sca: { status: "none", note: "no secret" },
	define: "SUPPORT_COMMON_CRYPTO_LOCK",
	sources: ["lock.c"],
	headers: ["lock.h"],
	tests: ["test/lock.c", "test/ceiling.c", "test/smp.c"],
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
