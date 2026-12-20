export const phi = {
	kind: "module",
	name: "CRYPTO_CT",
	label: "Constant time",
	description: "Shared constant-time word helpers (mp_ct_barrier, mp_ct_barrier64, mp_ct_load32, mp_ct_store32, mp_ct_mask, mp_ct_eq, mp_ct_lt, mp_ct_select, mp_ct_cmov, mp_ct_memneq), the 32 x 32 -> 64 products mp_ct_mul() and mp_ct_muls(), and mp_crypto_wipe(), the wipe a module uses for every secret so the compiler cannot drop it as a dead store. Lengths are size_t, so a sizeof stays the same width as the pointer on every target. A series whose long multiply time depends on the operands (Cortex-M3) declares mulVartime: true, the configurator emits MP_ARCH_MUL_VARTIME, and mp_ct_mul() then builds the product from single-cycle 16 x 16 multiplies. A module that handles a secret requires CT instead of carrying its own copy. Not a crypto class of its own.",
	sca: { status: "none", note: "helpers, no secret of their own" },
	define: "SUPPORT_COMMON_CRYPTO_CT",
	sources: ["ct.c"],
	headers: ["ct.h"],
	tests: ["test/mul.c", "test/ct.c"],
	ctlint: {},
	headerDir: "crypto",
}
