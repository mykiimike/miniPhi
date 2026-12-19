# Architecture

## Boot and shutdown

`mp_kernel_init()` calls [[mp_crypto_rng_start()]] after the task pool exists. This starts the infrastructure, not the first seed: the function resets the generator state and creates one task named `RNG`, initially delayed by 100 ms. It reads no entropy, selects no hash, and leaves the ready flag clear. Calling start twice is harmless.

`mp_kernel_fini()` calls [[mp_crypto_rng_stop()]]. Stop waits for any previous stopping generation to clear, then marks `stopping`, clears the ready flag, and invalidates the task pointer under the RNG lock. Draws are rejected as soon as `stopping` is set. Stop signals task destruction in that locked section, reacquires the lock to wipe the DRBG, and finally clears `stopping`. Start and concurrent stop callers wait for the generation to clear. An in-flight sampling callback aborts before publication. Stop must not be called by the RNG callback itself or from an entropy source hook.

## Seed task and combiner

On the first wake, the ready flag is clear. The combiner selects a usable hash and samples the sources selected by `MP_CRYPTO_RNG_ADC_POLICY` before taking the DRBG lock:

```mermaid
graph TD
  A[RNG task wakes] --> B[Select usable hash]
  B --> C{Usable hash?}
  C -->|no| D[Take RNG lock]
  C -->|yes| E[Sample sources selected by policy outside RNG lock]
  E --> D
  D --> F{Current generation?}
  F -->|no| G[Mark task dead]
  F -->|yes| H{Already ready?}
  H -->|no| I[DRBG init if a source is healthy]
  H -->|yes| J[DRBG reseed if a source is healthy]
  I --> K{Operation succeeds?}
  J --> K
  K -->|no| L[Delay 100 ms]
  K -->|yes| M[Warnings and ready update]
  M --> N[Reset counter and rekey memory]
  N --> O[Signal sleep]
  L --> P[Release RNG lock]
  P --> A
  O --> Q[Release RNG lock]
  G --> Q
  Q --> R[Return]
  S[Draw count or seed age reaches its limit] --> A
```

The HSM read is explicit through [[mp_crypto_hsm_entropy()]]; the running combiner does not use the DRBG null-entropy convention. ADC and jitter samples are also complete before the final DRBG call. `COMBINE` samples ADC whenever available; `FALLBACK` skips it when HSM contributed, without marking it as failed. Healthy bytes from the sampled sources are concatenated, followed by four clock bytes and four stir-counter bytes. The initial nonce is four clock bytes for the strong context; the non-critical context appends one domain-separation byte (`0x01`).

A successful first init sets the ready flag only after source and fallback warnings have been emitted under the RNG lock. If every source or the final DRBG operation fails, the first attempt leaves the generator unready; a failed later reseed keeps the previous state. The task retries after 100 ms using the internal `_MP_CRYPTO_RNG_RETRY` constant.

## Callback lifetime and publication

Before publishing, each callback verifies under the RNG lock that `stopping` is clear, its task pointer is still current, and its task signal is not STOP or DEAD. Hash selection and its warning also occur in the initial locked section. This prevents an in-flight callback from initializing or publishing a combiner warning after stop, including a rapid stop/start generation change. Low-level HSM driver refusal/latch logs can still unwind during an in-flight architecture read; they do not publish DRBG state.

The final DRBG operation, warnings, ready update, draw-counter reset, memory rekey, task sleep or retry delay, and local buffer wipes all share one locked section. The task initializes or reseeds both the strong context and the separate non-critical context. `miniPhi/RNG/noncritical-v1` is used only for non-critical init; reseeds of both contexts use the same combined seed and no additional input. A successful non-critical operation also wipes its tail cache. Stop either precedes that section or follows it; there is no active-callback wait that could starve a lower-priority callback on a single core. Stir, source masks, and independent flat/read/generic warning flags are updated under the same lock. Fallback warnings precede publication of the new state, and task wake for a due reseed is also issued under the lock.

## Draw and reseed scheduling

[[mp_crypto_rng_bytes()]] performs the following steps:

1. Reject a null output pointer or an empty request.
2. Take the dedicated RNG pool lock.
3. Return `FALSE` if stopping is set or no seed has completed.
4. Increment the draw counter and determine whether the draw count or seed age makes a reseed due.
5. Generate the requested bytes while still holding the lock.
6. Wake the RNG task while still holding the lock when a reseed is due.
7. Release the lock and return the DRBG generate result.

Before the first seed, step 3 returns `FALSE` without waking the task: an early draw does not force or accelerate the initial seed. Once ready, a due draw wakes the task before releasing the lock, so stop cannot destroy the task between the pointer check and the wake. With nobody drawing, the task remains asleep.

| Control | Default | Meaning |
| --- | ---: | --- |
| `MP_CRYPTO_RNG_RESEED` | 256 | Draws between requested reseeds |
| `MP_CRYPTO_RNG_PERIOD` | 60000 ms | Maximum seed age before a draw requests a reseed |
| `MP_CRYPTO_RNG_HASH` | `AUTO` | SHA-256 when usable, else first usable registered hash |
| `MP_CRYPTO_RNG_ADC_POLICY` | `COMBINE` | Sample ADC always, or only when HSM did not contribute |
| `MP_CRYPTO_RNG_JITTER` | false | Enable cycle-delta sampling on capable targets |
| `MP_CRYPTO_RNG_JITTER_SAMPLES` | 32 | Counter deltas collected per attempt when enabled |
| `_MP_CRYPTO_RNG_RETRY` | 100 ms | Delay after a failed attempt; internal constant |

## Locking

The generator has its own one-slot `MP_CRYPTO_POOL`, recursive at the crypto ceiling. It does not take the legacy global `mp_crypto_lock()` for a draw. Source sampling happens outside this RNG lock; only the final init/reseed and application draws hold it.

The HSM has a second dedicated pool around its architecture read, startup, health state, and failure window. Nested pool order is module, curve, bignum, RNG, HSM, engine. The combiner releases the HSM pool before taking the RNG pool for the final DRBG operation. Hash and hardware-engine locks may still be taken inside the RNG critical section. Stop does not wait for source sampling; the generation check aborts a stale callback. Lifecycle waiters yield outside the RNG lock, avoiding priority starvation and scheduler-versus-crypto lock inversion.

An interrupt must not draw, sample, or reseed: these locks may spin and the holder runs at the crypto ceiling.

## Memory canaries

When `SUPPORT_COMMON_MEM` is enabled, the first successful seed also attempts [[mp_mem_rekey()]] in the final locked section. The memory pool draws a new unsigned-long key and rewrites every chunk canary and free-list link in one critical section. If the pool is not ready or the draw fails, the RNG leaves the rekey pending and can try again after a later successful reseed.
