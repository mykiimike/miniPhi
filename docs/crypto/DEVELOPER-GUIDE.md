# Writing or changing a cryptographic module

Written on 11 December 2026 by Michael Vergoz, as part of the audit in [`AUDIT-2026-12-11.md`](AUDIT-2026-12-11.md).

Rules and tools for work in `common/crypto/` or `arch/*/crypto/`. The
reasons are in [`THREAT-MODEL.md`](THREAT-MODEL.md), the current state in
[`AUDIT-2026-12-11.md`](AUDIT-2026-12-11.md).

## 1. Declaring the module

In the module's `_phi.js`:

```js
requires: ["CT", "LOCK"],          // CT as soon as a secret is handled, LOCK as soon as shared state or an engine is touched
tests: ["test/vec.c"],             // the first test includes the source: ctlint compiles it
ctlint: { exempt: [] },            // the module is linted; exempt lists only functions on public data
```

An exemption is justified by a comment above `ctlint` (see
`sign/mldsa/_phi.js`). A security setting goes in `settings` with a safe
default; a bool emits its `#define` only when true.

Layering rule: no architecture code in `common/`, `drivers/` or `app/`.
Hardware goes through `mp_arch_*` functions and an `MP_ARCH_*` capability
declared by the series.

## 2. Constant time (`crypto/ct.h`)

On a secret value:

- no `if`, `?:`, `&&`, `||`, `switch` or loop whose condition depends on the secret;
- no array index that depends on the secret;
- no `/` or `%` (divides are variable-time on every core);
- no 32×32 → 64 product in C: use `mp_ct_mul` or `mp_ct_muls`, which do 4 16×16 products on a `mulVartime` core (Cortex-M3).

| Function | Role |
|---|---|
| `mp_ct_barrier(x)` | makes `x` opaque to the optimiser |
| `mp_ct_mask(bit)` | `0` or `0xFFFFFFFF` from the low bit |
| `mp_ct_is_zero`, `mp_ct_eq`, `mp_ct_neq`, `mp_ct_lt`, `mp_ct_ge` | comparisons returning 0 or 1 |
| `mp_ct_select(mask, a, b)` | `a` when the mask is all ones, `b` otherwise |
| `mp_ct_cmov(dst, src, size, bit)` | conditional copy that writes every byte |
| `mp_ct_memneq(a, b, size)` | buffer comparison without early exit (tags, MACs) |
| `mp_ct_mul`, `mp_ct_muls` | 64-bit products safe on Cortex-M3 |
| `mp_ct_public(x)`, `mp_ct_public_mem(p, size)` | marks a secret-derived value the protocol publishes (tag check result, rejection decision, signature field). No code in the firmware; `cttaint` stops tracking it there |

Branch on a secret-derived value only through `mp_ct_public`, and only when
that value really is public. Each call site is a declassification a
reviewer must be able to justify.

A hand-built mask must go through `mp_ct_barrier`: GCC 16 on rv32imc turned
`mp_ct_cmov` back into a branch without that barrier. Check the assembly on
the RISC-V targets when writing a new selector.

## 3. Wiping

- Wipe every temporary secret (key, nonce, keyed hash state, intermediate buffer) with `mp_crypto_wipe(p, size)`, never `memset`: the compiler may drop a dead `memset`.
- One exit label per function that handles secrets, so the error paths wipe too.
- On an authentication failure or a detected fault, wipe the output before returning the error.

## 4. Concurrency

`mp_crypto_lock()` returns a key to pass to `mp_crypto_unlock()`. Every
public function that touches static state (module buffers, DRBG, hardware
engine) takes this lock; the work happens in a `_..._locked` function.
Avoid slow or blocking code under the lock where possible: on a single
core or several it raises the task to `MP_CRYPTO_LOCK_CEILING` (the kernel
ceiling unless the build lowers it). The owner is the task, so a task on
the other core waits and a lower task on the same core cannot start. A
task above a lowered ceiling must not call crypto: the call prints one
notice and runs at the kernel ceiling, and on top of a same-core holder it
does not return.

A host test that includes `lock.c` defines `SUPPORT_COMMON_CRYPTO_LOCK`
before `<mp.h>`. Without a scheduler, `common/test/mp.h` then provides
`mp_task_t`, `mp_task_current()` (NULL), `MP_TASK_PRIORITIES` and a
kernel ceiling above 0. Do not redefine them in the test.

## 5. Randomness

`mp_crypto_rng_bytes()` can fail, and always fails on ESP32 today. A module
must either refuse (key generation, blinding) or fall back to a documented
standard deterministic construction (RFC 6979, FIPS 205), and say so in its
`_phi.js`. Never carry on with an unfilled buffer.

## 6. Hardware engines

An `mp_arch_*` function that can fail returns a status, and the common
module keeps a complete software path: a failed hardware block or digest is
redone in software (see `cipher/aes/aes.c` and `hash/sha256/sha256.c`). An
engine never returns zeros as a success. On the arch side: take the crypto
lock (on ESP32, `mp_arch_crypto_lock()` from
`arch/esp32/crypto/engine.h`), clear the data registers at the end, and
bound every wait. A host test simulates the engine
(`common/test/arch/*.h`, `test/hw.c`).

## 7. Tools

| Command | What it does |
|---|---|
| `node config/test.js` | builds and runs every host test (`-Wall -Wextra -Werror`) |
| `MP_TEST_SCA=1 node config/test.js` | the same tests on the masked paths |
| `MP_TEST_SAN=1 node config/test.js` | the same under ASan and UBSan |
| `MP_TEST_CFLAGS="-D..." node config/test.js` | extra compiler flags, for example `-DMP_CRYPTO_SCA_ENCAPS=1`, `-DMP_CRYPTO_SCA_SHUFFLE=0` or `-O2 -DMP_CRYPTO_SCA_HASHSIG=1` with `MP_TEST_SCA=1` |
| `node config/tvla.js [path...]` | Welch t-test leakage tests (`-DMP_CRYPTO_SCA=1 -DMP_CRYPTO_MASK_TVLA -O2`) |
| `node config/scalint.js [--strict] [--doc]` | checks the `sca` field of every crypto module; `--doc` refreshes the table in `THREAT-MODEL.md` |
| `node config/ctlint.js [NAME...]` | assembly lint on 7 targets; `--all` also reports unlinted modules |
| `make dudect` | Welch t-test on the host (`common/crypto/ct/test/dudect.c`) |
| `node config/cttaint.js [name...]` (`make cttaint`) | secret taint with clang MemorySanitizer: every harness in `common/test/cttaint/` poisons the secret, and a branch or an address computed from it is reported (`-O1`, `-O2`, and with `MP_CRYPTO_SCA`) |
| `node config/ci.js [board[:group]...]` | cross builds and sizes; `ci.log` in `build-ci-<board>-<group>/` |
| `node config/headless.js <config.js> [out] [--make]` | generates a build without the UI |

`ctlint` proves the absence of divides and, on M3, of long multiplies in
the compiled code. It does **not** see branches or memory accesses.
`cttaint` covers those on the host build (clang, x86-64) for the paths its
harnesses exercise; target compilers can still introduce a branch, which
only the assembly shows.

To add a dudect target, define a `dudect_target_t` (`prepare` fills two
input classes, `run` performs the operation) in `dudect.c`. A \|t\| below
4.5 only means nothing was detected on this host.

## 8. Before shipping

1. Official vectors (KAT) and, where possible, Wycheproof; a test that fails on the old code when fixing a bug.
2. `node config/test.js` and `MP_TEST_SAN=1 node config/test.js`.
3. `node config/ctlint.js` clean, with no unjustified new exemption.
4. `node config/ci.js`: no board in `failed`; note the size change.
5. Update `AUDIT-2026-12-11.md` when a guarantee or a limit changes, stating the level of evidence.
6. `node config/scalint.js` with no error, and `node config/tvla.js` for a module that declares `tvla`.

## 9. Side-channel protection

Power and EM analysis (DPA, CPA) is covered in [`SCA.md`](SCA.md). The
switch is `MP_CRYPTO_SCA`, off by default. A module author:

- sets `sca: { status, note }` (`masked`, `blinded`, `hedged`, `partial`, `none`, or `todo` while the work is open);
- for `masked` or `partial`, lists leakage tests in `tvla` and keeps each program under about a minute;
- adds `"MASK"` to `requires` when the status is `masked`, `blinded`, `hedged` or `partial`;
- keeps the unprotected behaviour, results and sizes when the setting is off;
- when it is on, calls `mp_crypto_mask_start()` before the secret is used and fails the operation if that fails, with no unmasked fallback, then `mp_crypto_mask_stop()` and `mp_crypto_wipe()` on the shares;
- keeps a hardware engine only when the series also declares `MP_ARCH_<SAME>_SCA`; a fuse path is left as it is;
- probes one share with `MP_CRYPTO_MASK_PROBE`, never an unmasked secret and never the two shares of one word back to back.
