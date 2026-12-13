# Side-channel protection

Written on 11 December 2026 by Michael Vergoz.

What `MP_CRYPTO_SCA` changes, how the masking works, when a hardware engine
may stay on, how the inventory is checked, and how a leakage test is
written. The attacker is A4 in [`THREAT-MODEL.md`](THREAT-MODEL.md). The
current entropy limits are in [`AUDIT-2026-12-11.md`](AUDIT-2026-12-11.md).

## 1. The setting

`MP_CRYPTO_SCA` is a bool setting of the MASK module. The default is off.
The configurator emits `#define MP_CRYPTO_SCA` only when the setting is
on; a firmware tests it with `#ifdef`. Host tests turn it on with
`MP_TEST_SCA=1`, which adds `-DMP_CRYPTO_SCA=1`.

With the setting off, behaviour, results, sizes and the timing class stay
those of the unprotected code. The masked sources compile away, or the
module takes the path it took before the setting existed. The existing
vector tests are the check.

With the setting on, the secret path uses the masking in section 2. The
results match the unprotected path, and the same vectors pass. A scheme
that becomes hedged (the signature bytes are no longer unique) checks a
signature by verifying it on that pass, instead of comparing bytes.

Every protected operation calls `mp_crypto_mask_start()` before it uses a
secret. If that returns FALSE, the operation returns failure, writes no
secret output, and does not fall back to the unmasked path. Before
returning it calls `mp_crypto_mask_stop()` and `mp_crypto_wipe()` on every
share buffer. A host test forces the empty-entropy failure with
`test_mask_entropy_fail = 1` (declared by the host `mp.h` when
`MP_CRYPTO_SCA` is set).

`MP_CRYPTO_SCA_ENCAPS` is a number setting of the same module, 0 or 1,
default 0. A number so that the emitted `#define` always has a value for
`#if`. With `MP_CRYPTO_SCA` it also runs ML-KEM, FrodoKEM and HQC
encapsulation on shares; without `MP_CRYPTO_SCA` it does nothing. Host
tests set it with `MP_TEST_CFLAGS=-DMP_CRYPTO_SCA_ENCAPS=1`. The coins
then come from the caller of `mp_crypto_*_encaps` in the clear; the
`mp_crypto_*_encaps_rng` variants and the generic
`mp_crypto_kem_encaps_rng` draw them as two shares, one from
`mp_crypto_rng_bytes()` and one from the mask generator, so they are never
whole.

`MP_CRYPTO_SCA_SHUFFLE`, same module, 0 or 1, default 1: with
`MP_CRYPTO_SCA`, independent masked steps run in a random order drawn
from the mask generator (section 2). The outputs do not change.

`MP_CRYPTO_SCA_HASHSIG`, same module, 0 or 1, default 0: with
`MP_CRYPTO_SCA`, the secret WOTS+, FORS (SLH-DSA) and LM-OTS (LMS) chain
values stay on masked SHA-256 until the step that publishes them. Off by
default because of its cost: on the host, about 12 times masking alone
for SLH-DSA and 130 times for LMS.

LMS keeps SEED and I independent. A 48-byte seed is SEED then I. A
32-byte seed sets I to the first 16 bytes of SHA-256(SEED || u16str(0xffff)
|| 0xff). Under `MP_CRYPTO_SCA` that hash is the masked SHA-256 and I is
opened, because the public key carries it. The LM-OTS randomizer C is
SHA-256(I || u32str(q) || u16str(0xfffd) || 0xff || SEED) on the same
masked hash when the setting is on.

A masked key that is refreshed by each operation (ML-KEM, FrodoKEM, HQC,
ECDSA P-256, Ed25519, ML-DSA) is written back once, at the end of a
successful call. That write is not atomic. A caller that keeps the key in
persistent memory works on a copy, or uses the second-slot variants:
`*_decaps_to` and `mp_crypto_kem_decaps_to` for the KEMs, `*_sign_to` and
`mp_crypto_sign_to` for the signatures. The input key is never written;
switch slots only after success.

A module that protects a secret adds `"MASK"` to `requires` in its
`_phi.js`.

## 2. Masking model

Two shares, first order. Boolean sharing is `x = x0 ^ x1`. Arithmetic
sharing is `x = x0 + x1` modulo 2^k, or modulo a prime q below 2^30.

The two shares of one value are never combined outside a gadget, and
neither are the shares of two values that depend on each other. A linear
step runs on each share on its own. A non-linear step uses a gadget from
`<crypto/mask.h>`:

| Gadget | What it computes |
|---|---|
| `mp_crypto_mask_and`, `mp_crypto_mask_and64` | Boolean AND. The second operand is refreshed inside the gadget |
| `mp_crypto_mask_add`, `mp_crypto_mask_add64`, `mp_crypto_mask_sub` | Addition and subtraction on Boolean shares, modulo 2^32 or 2^64 |
| `mp_crypto_mask_a2b`, `mp_crypto_mask_b2a` | Conversion modulo 2^k, k from 1 to 32: a2b through one masked addition, b2a by Goubin. Goubin's a2b loop is not used, because its successive carries share one mask and the transition between them leaks |
| `mp_crypto_mask_a2b_q`, `mp_crypto_mask_b2a_q` | Conversion modulo q |
| `mp_crypto_mask_b2a_wide` | Boolean shares of a multi-word integer below 2^bits to integer shares, `x = x0 + x1 - 2^(bits+64)`, by Goubin over the whole word chain. The 64-bit pad keeps each share's top bits independent of x; each share is then reduced mod n on its own (ECDSA, Ed25519). Up to `MP_CRYPTO_MASK_WIDE_MAX` words; fewer than bits + 65 bits, or more words, returns FALSE |
| `mp_crypto_mask_is_zero` | 1 when the shared word is 0. Only that bit is unmasked: use it for a decision the protocol already reveals |
| `mp_crypto_mask_zero_mask` | Shares of an all-ones word when the shared word is 0, all-zero otherwise. Nothing is unmasked; the mask then selects on shares |
| `mp_crypto_mask_shuffle` | A random permutation of 0..n-1 (Fisher-Yates with rejection, n up to 65535) from the mask generator |
| `mp_crypto_mask_refresh`, `mp_crypto_mask_refresh64` | New shares of the same value |

One protected operation owns one `mp_crypto_mask_rng_t`.
`mp_crypto_mask_start()` keys it from 32 bytes of
`mp_crypto_mask_entropy()` and expands them with ChaCha8.
`mp_crypto_mask_word()` and `mp_crypto_mask_fill()` draw from that
generator. `mp_crypto_mask_entropy()` reads `mp_crypto_rng_bytes()`
unless the build overrides it. Without entropy, `mp_crypto_mask_start()`
returns FALSE and wipes the generator. The operation then fails. It does
not run unmasked.

A loop may reject a fresh mask word and draw another. The condition of
that loop is the random word. It is not the secret. Every other
secret-dependent branch, index or division stays forbidden; comparisons
and selections go through `mp_ct_*` in `<crypto/ct.h>`.

The only values that are unmasked are those the protocol already treats
as public: a ciphertext, a tag, a signature, a shared secret returned to
the caller, a rejection bit. The function comment says which, and why.

A secret that lives in a key and is reused, such as a KEM private key, is
stored as two shares while the setting is on. Each use refreshes them.
The key buffer is writable (`decaps(void *priv, ...)`).

`MP_CRYPTO_MASK_PROBE(v)` marks an intermediate for the host leakage test
in section 5. In firmware the macro is empty. Probe one share, or a word
that fresh randomness still masks. Do not probe an unmasked secret. Do
not probe the two shares of one word one after the other: the test records
the Hamming distance between consecutive probes, and that distance is then
the Hamming weight of the unmasked word.

Masked Keccak-f[1600] (`mp_crypto_mask_keccak_*`, `mask/keccak.c`) and
masked SHA-256, SHA-384 and SHA-512 (`mp_crypto_mask_sha256_*`,
`mp_crypto_mask_sha512_*`, `mask/sha2.c`) are the shared hash paths. A
module with a secret input uses those, not the unmasked hash, when the
setting is on.

HQC budgets `4*omega` candidates per secret support (`y`, then `x`) and
always runs all trials. In the ideal SHAKE stream model,
with `j < omega` distinct positions accepted, the conditional rejection
probability per trial is `(2^24 - T + j*(T/n)) / 2^24`, where `T` is the
rejection threshold and `n` the vector length. It is below `1/128` for all
three parameter sets. Exhaustion requires at least `3*omega+1` rejections,
so a union bound over subsets of trials gives probability at most
`2^(4*omega) * (1/128)^(3*omega+1) = 2^(-17*omega-7)` per support.
Key generation and masked import return failure without publishing a key
if either support is exhausted; only their combined status is public.
Decapsulation combines exhaustion with the ciphertext check and selects
the implicit-rejection secret without opening the exhaustion bit, the
acceptance count, or the offset of `x`.

## 3. Hardware hooks

A hook such as `MP_ARCH_AES`, `MP_ARCH_SHA256` or `MP_ARCH_HMAC` stays on
the accelerator only when that engine also has a side-channel capability.
Otherwise, with `MP_CRYPTO_SCA` defined, the module takes the masked
software path:

```c
#if defined(MP_ARCH_AES) && (!defined(MP_CRYPTO_SCA) || defined(MP_ARCH_AES_SCA))
```

The capability is `MP_ARCH_<SAME>_SCA` (`MP_ARCH_AES_SCA`,
`MP_ARCH_SHA256_SCA`, `MP_ARCH_HMAC_SCA`, and the same shape for the other
engines). No series declares one. The configurator emits it the same way
as the other `MP_ARCH_*` capabilities, from the series `_phi.js`.

A fuse path (`*_fuse`, the key stays inside the hardware) is unchanged.
Software has no shares to mask: the key never leaves the engine. The
module description says so.

## 4. Inventory

Every module under `common/crypto` declares `sca: { status, note }` in
its `_phi.js`.

| Status | Meaning |
|---|---|
| `masked` | the secret path runs on shares |
| `blinded` | algebraic randomisation, such as a random base or a random multiplier |
| `hedged` | fresh randomness makes the inputs of a DPA unpredictable |
| `partial` | part of the path is protected; the note names what is not |
| `none` | nothing to protect; the note says why |
| `todo` | not done |

`node config/scalint.js` loads the catalog and checks every module whose
directory is under `common/crypto`:

- `sca` is present, and `status` is one of the six values above;
- `note` is non-empty, except for `todo`;
- `masked`, `blinded`, `hedged` and `partial` mention `MP_CRYPTO_SCA` in
  the module sources and list `MASK` in `requires`;
- `masked` and `partial` declare a non-empty `tvla` array.

Errors fail the process. `todo` is printed as a warning. `--strict` fails
on `todo` as well. `--doc` rewrites the table of module, status and note
in [`THREAT-MODEL.md`](THREAT-MODEL.md), between `<!-- sca:begin -->` and
`<!-- sca:end -->`, and prints a count of each status. The same count is
printed without `--doc`.

## 5. Leakage tests

`common/test/tvla.h` is a host-only harness. A test includes `<mp.h>`,
then `<tvla.h>`, and is built with `-DMP_CRYPTO_SCA=1
-DMP_CRYPTO_MASK_TVLA`. `node config/tvla.js` uses the flags of
`config/test.js` plus `-O2`, those two defines, and `-lm`.
`MP_TEST_SAN=1` adds ASan and UBSan, as for the other host tests. A path
argument keeps the tests whose path contains it. A missing file, a
compiler error or a non-zero exit fails the run.

```c
typedef void (*tvla_op_t)(int fixed, void *ctx);
int tvla_check(const char *name, tvla_op_t op, void *ctx, unsigned int traces);
```

`tvla_check` calls `op` once per run. It draws the class itself, with a
seeded xorshift, not with the mask generator: `fixed` is 1 or 0. Inside
`op`, the secret is one fixed value when `fixed` is 1 and a fresh random
value when `fixed` is 0. Public inputs are random in both classes, from
the host generator (`rand` or another xorshift), again not from
`mp_crypto_mask_word`. Shares are drawn fresh on every run, from the mask
generator.

`void mp_crypto_mask_tvla_probe(uint32_t v)` is what
`MP_CRYPTO_MASK_PROBE` calls in this build. Each call appends two samples
for that run: the Hamming weight of `v`, and the Hamming distance between
`v` and the previous probe (the previous value starts at 0). The samples
of one run are one trace.

The t-test is Welch's, computed online. Each sample index keeps a running
mean and a running second moment per class, so the memory is proportional
to the number of samples, not to traces times samples. The trace grows as
probes appear. `TVLA_MAX_POINTS` caps it (default 2^20); further probes
are ignored. The runs are split into two halves, the first half of the
runs and the second. A sample is a failure only when its absolute t
exceeds 4.5 in both halves. Traces that differ in length are cut to the
shortest. The function prints one line: the name, the number of traces,
the number of samples that were tested, the maximum absolute t of each
half, and the verdict (`pass` or `FAIL`). It returns 0 when no sample
failed, and 1 otherwise.

The module lists its programs in `_phi.js`:

```js
tvla: ["test/tvla.c"],
```

The path is relative to the module directory. Keep each program under
about a minute.

A program needs two controls, so a silent harness cannot pass. An
operation that probes an unmasked word, for example `x0 ^ x1`, must make
`tvla_check` return 1. An operation that probes a single share must make
it return 0. Use a fixed secret whose Hamming weight is not 16: a uniform
32-bit word has mean weight 16, and Welch's test compares means, so a
fixed word of weight 16 can hide in the value model.
`common/crypto/mask/test/tvla.c` runs the controls and the gadgets `and`,
`add`, `sub`, `and64`, `add64`, `a2b`, `b2a`, `a2b_q` (q = 3329 and
q = 8380417), `b2a_q`, `refresh`, `b2a_wide` (256 and 512 bits, at 0 and
at the maximum), `zero_mask` and `shuffle`.

HQC-1 (`common/crypto/kem/hqc/test/tvla.c`) scores the masked
decapsulation and the masked keygen and encapsulation secret steps as
separate harnesses. `hqc1-open` probes an unmasked word and must fail.
The others probe one share: seed derivation (`hqc1-seed`), two support1
trials, a scatter of those slots and a 64-byte gather of the continuation
(`hqc1-support1`), the sparse-by-dense product and `v - u*y` (`hqc1-mul`),
Reed-Muller symbols 0, 15, 30 and 45 (`hqc1-rm`), syndromes (`hqc1-syn`),
Berlekamp (`hqc1-elp`), the message-only correction (`hqc1-forney`),
re-encryption at sampler weight 2 (`hqc1-reenc`), the ciphertext comparison
and the K' / K_bar selection (`hqc1-fo`), and G (`hqc1-g`). A full
4*omega budget, every Reed-Muller symbol, or weight omega_r is long enough
that 4.5 in both halves rejects a clean run by chance, so those hooks score
the same code on a shorter slice. Last host run, maximum |t| of each half:
open 32.29/35.69, seed 4.18/3.90, support1 4.70/5.00, mul 4.02/4.25, rm
5.52/5.55, syn 1.78/1.27, elp 5.36/4.71, forney 3.34/3.90, reenc 5.36/5.45,
fo 5.01/4.36, g 3.69/3.85. This is the Hamming-weight and Hamming-distance
probe model, not a power or EM measurement. Share ordering on a target
stays unverified (§6).

## 6. Limits

The countermeasure is first order. Combining two samples (a second-order
attack) is not addressed.

Shuffling (`MP_CRYPTO_SCA_SHUFFLE`) covers the coefficient and row loops of
ML-KEM, FrodoKEM, HQC and ML-DSA, the scalar steps of ECDSA and Ed25519
(ladders, reductions, products). A step whose order is decided by a
rejection stays in order (ML-DSA ExpandS, the FrodoKEM CDF walk beyond its
chunk, the HQC support1 trials). Shuffling adds noise against an attack that must locate one
operation; it does not make a first-order leak second order, and its
benefit was not measured.

The mask generator is ChaCha8, keyed per operation from 32 bytes of
`mp_crypto_rng_bytes()`. Its state is not masked. Recovering it from a
single trace would give every mask of that operation; that attack is
assumed out of reach and was not tested.

The host test is a value model: the Hamming weight of each probed word,
and the Hamming distance between two consecutive probes. It is not a
power or EM trace. It runs on the host, on the code gcc produced at
`-O2`. A `pass` says that this model saw no mean difference on this
machine. It says nothing about a Cortex-M, a RISC-V core or an Xtensa
core. On those cores a register overwrite or a bus transition can combine
two shares that the value model counts as separate samples. No target has
been measured in a lab.

To reduce that risk, the linear steps of the masked KEM decapsulations
(ML-KEM, FrodoKEM, HQC), the masked Keccak absorb and squeeze, and the
masked SHA-2 output run share 0 over a whole object, then a compiler
barrier and a scrub, then share 1. This is a code-level measure: the
generated assembly was not reviewed on each target, and the gadgets
(`and`, `add`, `a2b`, `b2a`, `b2a_wide`, `is_zero`, the Keccak chi step)
still handle both shares together by construction. Portable C cannot fix
which register holds what; that would take gadgets written in assembly
for each core, under `arch/`.

Entropy bounds the masks. `mp_crypto_mask_start()` fails when
`mp_crypto_rng_bytes()` fails, and the protected operation fails with it.
On ESP32, ESP32-S3, ESP32-C3 and ESP32-C6 the DRBG is never seeded: no
temperature channel is declared, and the C6 HSM refuses, so
`mp_crypto_rng_bytes()` always fails (fail closed, see the audit). With
`MP_CRYPTO_SCA` those targets do not complete a protected operation, and
they do not run it unmasked either. On STM32 and RP2350 the only seed is
the ADC, which is not an evaluated entropy source. The masks are only as
unpredictable as that ADC.
