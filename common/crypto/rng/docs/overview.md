# {{phi.label}}

{{prose phi.description}}

## Two stages

The random generator has two distinct stages:

1. **Entropy sources** supply seed material. The available sources are the HSM through [[module:CRYPTO_RNG_HSM]], the die sensors through ADC, and optional cycle-counter jitter. Each source has its own health verdict.
2. **HMAC-DRBG**, provided by [[module:CRYPTO_RNG_HMAC_DRBG]], mixes the combined seed with its secret state and expands it into application bytes. Its keyed HMAC Update function is the mixer; no separate MAC mixer is needed in front of it.

The second stage cannot compensate for weak first-stage entropy. Concatenating sources does not create entropy either: the security of the complete generator depends on the entropy actually supplied and on HMAC remaining a secure pseudorandom function.

## Start, first seed, and DRBG init

Three events must not be confused:

1. [[mp_crypto_rng_start()]] resets the state and creates the RNG task with an initial 100 ms delay. It reads no entropy, selects no hash, and leaves the generator unready.
2. On the first task wake, the combiner selects a usable hash and samples every available source outside the DRBG lock. HSM is read explicitly, ADC samples are checked, and jitter deltas are checked when enabled.
3. If at least one source is healthy, the task appends clock ticks and the stir counter, then calls [[mp_crypto_hmac_drbg_init()]] under the RNG lock. Success sets the ready flag, resets the draw counter and timestamp, attempts the memory rekey, and puts the task to sleep. If no source is healthy, the task retries after 100 ms.

Before the third event, [[mp_crypto_rng_bytes()]] returns `FALSE`; an early draw does not force the first seed. The complete sequence is **start → task wake → source combiner → DRBG init → ready**.

Stop marks `stopping`, clears the ready flag, and invalidates the current task under the RNG lock; draws are rejected immediately and an in-flight sampling callback aborts before publication. Final publication, task actions, and the DRBG wipe are serialized under that lock. Start and concurrent stop callers wait for the stopping generation to clear. Source masks, stir, and independent warning flags are updated under the RNG lock, and fallback warnings are emitted before a new state becomes visible.

## Current data path

```mermaid
graph TD
  A[RNG task needs a seed or reseed] --> B[Select usable hash]
  B --> C[HSM read and health verdict]
  B --> D[ADC samples and health verdict]
  B --> E[Optional jitter deltas and verdict]
  C --> F[Combine healthy source bytes]
  D --> F
  E --> F
  F --> G{At least one healthy source?}
  G -->|no| H[Retry in 100 ms]
  G -->|yes| I[HMAC-DRBG init or reseed]
  I --> J[mp_crypto_rng_bytes]
  J --> K[KEM signature and system callers]
  J --> L[SCA mask generator]
  J --> M[Memory canary rekey]
```

By default (`MP_CRYPTO_RNG_ADC_POLICY=COMBINE`), every available source is sampled on each attempt, including ADC when the HSM is healthy. With `FALLBACK`, ADC is sampled only when the HSM did not contribute to that attempt; a skipped ADC is neither healthy nor failed. Only healthy bytes are concatenated. A source failure does not discard healthy bytes from the other sources. A seed completed without HSM entropy prints a fallback warning and is not fit for long-term keys.

## Hash and jitter selection

`MP_CRYPTO_RNG_HASH` selects the hash. `AUTO`, the default, picks SHA-256 when usable and otherwise the first usable registered hash. A named hash that is absent or unusable refuses the seed with one warning instead of silently selecting another hash. The algorithm stays fixed in the DRBG context until free and restart.

`MP_CRYPTO_RNG_JITTER` is false by default. Enabling it requires a target that declares `MP_ARCH_CYCLE_COUNTER` and implements `mp_clock_cycle()`; other targets must leave it disabled.

## Public boundary

Applications draw bytes with [[mp_crypto_rng_bytes()]]. [[mp_crypto_rng_bytes_ex()]] adds an explicitly non-critical domain with a separate DRBG context and an unconsumed-tail cache; [[mp_crypto_rng_noncritical_bytes()]] is its convenience wrapper. [[mp_crypto_rng_generator()]] and [[mp_crypto_rng_hash()]] report the construction and hash labels; they do not report the source mix or per-source health.

The Architecture, HSM, ADC, Jitter, HMAC-DRBG, Usage, Cache, Security, and References pages describe the current implementation, its ADC policy, its security domains, its remaining limits, and the normative/code sources behind them.
