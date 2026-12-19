# Cycle-counter jitter

## Enabling and architecture support

`MP_CRYPTO_RNG_JITTER` is a boolean setting, false by default. Enabling it on a target without `MP_ARCH_CYCLE_COUNTER` is a compile error. A capable target implements `mp_ret_t mp_clock_cycle(uint32_t *out)` as a wrapping 32-bit raw counter and returns `FALSE` when no valid snapshot is available.

| Target | Counter and enablement |
| --- | --- |
| ESP32-C6 | Low 32 bits of SYSTIMER unit 0 at 16 MHz, enabled by `mp_clock_init()` |
| RP2350 | DWT `CYCCNT`; core 0 enables it at boot and core 1 enables its own counter when jitter is enabled |
| STM32 F1 | DWT `CYCCNT`, enabled by `mp_clock_init()` |
| STM32 F4 | DWT `CYCCNT`, enabled by `mp_clock_init()` |

Other architectures must leave the setting disabled until they provide a counter and declare the capability.

On ESP32-C6, `_now()` keeps the latch and high/low reads in one interrupt-safe section and bounds every poll (8 attempts of 10000 spins). This prevents torn snapshots and an infinite interrupt-disabled wait. On timeout it returns `FALSE` without reading the value registers: clock init fails, `mp_clock_us()` returns 0, and the jitter source is refused with a read-failure warning. RP2350 and STM32 hooks also check that CYCCNT is enabled before returning a sample.

## Delta sampling and health check

One attempt reads an initial counter value and then up to `MP_CRYPTO_RNG_JITTER_SAMPLES` new values, currently 32. Each delta is `now - previous` in unsigned 32-bit arithmetic, so wraparound is defined. Deltas are encoded as four little-endian bytes, currently 128 bytes per attempt.

The source is refused when:

- a counter read returns `FALSE` (status `-2`, with an independent read-failure warning);
- fewer than `MP_CRYPTO_RNG_JITTER_LEVELS` distinct deltas are observed, currently 8 (status `-1`); or
- one delta repeats more than `MP_CRYPTO_RNG_JITTER_RUN` consecutive times, currently 4 (status `-1`).

Distinct deltas are compared directly as 32-bit words. A refusal wipes the encoded buffer and records a failed jitter verdict. Read failures, variation failures, and generic source warnings have independent one-time flags. Other source verdicts are unaffected.

| Setting | Default | Meaning |
| --- | ---: | --- |
| `MP_CRYPTO_RNG_JITTER` | false | Enable the source on a capable target |
| `MP_CRYPTO_RNG_JITTER_SAMPLES` | 32 | Deltas per attempt |
| `MP_CRYPTO_RNG_JITTER_LEVELS` | 8 | Minimum distinct deltas; keep it no greater than the sample count |
| `MP_CRYPTO_RNG_JITTER_RUN` | 4 | Maximum allowed identical consecutive deltas |

## Combination and security limit

Healthy deltas are concatenated with healthy HSM and ADC bytes outside the DRBG lock. Jitter can be the only healthy source, but that seed completes with the fallback warning and is not fit for long-term keys.

Nonzero or distinct counter deltas are not proof of entropy. Deterministic execution can produce constant, repeated, or predictable deltas, and the health check is only a heuristic. Target-specific timing characterization is still required before relying on jitter for key material.

The host jitter test uses a scripted counter to check wraparound, encoding, constant-delta refusal, counter read failure, jitter-only seed, ADC combination, independent warnings, and double-source failure. It does not measure physical jitter.
