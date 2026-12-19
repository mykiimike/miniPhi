# Security and validation

> **Fail closed before the first seed. Mix only healthy sources. Make every degraded mode explicit.**

## At a glance

| Question | Current answer |
| --- | --- |
| When is output available? | Only after a successful seed; otherwise `FALSE` |
| Default recipe | `COMBINE`, reseed **256**, jitter **off**, hash `AUTO` |
| Strong path | Standard HMAC-DRBG, **no tail cache** |
| Non-critical path | Separate context, dedicated nonce, **FIFO tail cache** |
| Stop | `stopping` set, ready cleared, draws rejected, DRBG wiped under the RNG lock |

## Trust boundaries

- The DRBG key and chaining value are secret state. Init, reseed, additional input, and the post-generate Update mix input through keyed HMAC; stop wipes the context.
- No output is intentionally returned before the first successful seed. Every `FALSE` return means **no random bytes available**.
- Health tests detect failures; they do **not** prove entropy. Concatenating healthy-looking sources neither measures nor increases actual min-entropy.
- Generate provides no prediction resistance by itself. Fresh entropy arrives only when the outer task reseeds.
- Public labels identify the generator and hash, not the source mix or per-source health. Fallback warnings are logs, not a queryable security property.

## Source scorecard

| Source | Health check and failure policy | Trust limit |
| --- | --- | --- |
| **HSM** | SP 800-90B RCT cutoff 21 and APT cutoff 311 over 512 bytes; 1024 startup bytes; dedicated lock; **3 failures in the last 8 public reads** latch until system reset | Cutoffs assume 1 bit/byte and APT tracks the window’s first value. ESP32-C6 currently refuses every read; host simulations prove no target entropy |
| **ADC** | Up to 128 TEMP/VREF low bytes; at least 8 distinct levels or the source is refused and wiped | Combined channels can hide a flat channel; monotonic values can look diverse. Ticks and `stir` are not validated entropy. No `MP_ADC_CHANNEL_TEMP` means no ADC source |
| **Jitter** | 32 wrapping deltas; at least 8 distinct values and at most 4 identical consecutive values; counter read failure also refuses the source | **Off by default**. Deterministic execution can still predict deltas; target characterization is required before trusting keys. Jitter-only seeds carry the fallback warning |

### ADC policy: independence versus cost

| Policy | Behavior | Tradeoff |
| --- | --- | --- |
| `COMBINE` — default | Sample ADC on every attempt, even with a healthy HSM | Better independence, but more conversions and possible ADC contention |
| `FALLBACK` | Sample ADC only when HSM did not contribute | Less work and less contention, but less independent mixing |

Healthy bytes are concatenated **without an entropy estimate**. A seed completed without HSM entropy prints a fallback warning and is **not fit for long-term keys**. Source-specific warnings are independent and emitted once per start.

## Contexts, nonces, and cache

| Context | Init personalization | Initial nonce | Reseed input | Tail cache |
| --- | --- | --- | --- | --- |
| **Strong** | Empty | 4 clock bytes | Same combined seed, **no additional input** | None |
| **Non-critical** | `miniPhi/RNG/noncritical-v1`, **init only** | The same 4 clock bytes **plus domain byte `0x01`** | Same combined seed, **no additional input** | FIFO tail only; wiped on reseed and stop |

The non-critical cache contains **only unconsumed tail bytes**. Already returned bytes are never cached and are wiped as they are drained. Its tradeoff is explicit: tail bytes are already determined by the previous `V`, so reading the cache can reveal output before the application receives it and extends its lifetime. This path is only for uniqueness-only, non-security applications.

The strong API keeps the standard no-cache path. Domain separation prevents non-critical callers from sharing state or cached output with strong callers. Generate-based reseed accounting and age-based wakeups still apply.

## Failure and concurrency rules

- **No healthy source on the first attempt:** no seed, `FALSE`, retry after 100 ms. A failed later reseed preserves the previous state.
- **Locking:** RNG and HSM pools may spin and must not be taken from an interrupt. Sampling occurs outside the DRBG lock; publication, `stir`, source masks, warnings, and task actions occur under it.
- **Stop:** uses a `stopping` generation, not an active-callback wait, so a higher-priority caller cannot starve a lower-priority callback on one core. Ready is cleared immediately and draws check `stopping`. Start and concurrent stop callers wait for that generation to clear.
- **Warnings:** flat, read-failure, and generic flags are independent. Fallback warnings precede publication of the new state.
- **Driver logs:** low-level HSM logs can still unwind during an in-flight read; they do not publish DRBG state. Host multithread tests do not prove same-core interrupt exclusion.

## Remaining work — not implemented

- Target entropy characterization.
- Public source-health reporting.
- Per-channel ADC health tests.
- Measured min-entropy estimation.
- Policy control over fallback-only seed use.
- Generation fencing for low-level HSM driver logs.

These are future work, not properties of the current implementation.

## Host validation matrix

| Test | Current coverage | Important limit |
| --- | --- | --- |
| `test/rng.c` | No draw before seed; stuck and flat ADC refusal; one warning; two pthreads with distinct outputs; locks released; stop wipes access | Host interrupt mask is a no-op; not a same-core exclusion proof |
| `test/fallback.c` | Healthy HSM and ADC are combined; refusing HSM leaves ADC with one fallback warning and working draws | Simulated architecture entropy block |
| `test/combiner.c` | Healthy sources, either source degraded, independent warnings, double failure with and without an earlier seed | Simulated sources only |
| `test/policy.c` | `FALLBACK` skips ADC while HSM contributes, samples it on HSM failure, and preserves state on double failure | Default `COMBINE` is covered by `combiner.c` |
| `test/cache.c` | Extended Generate tail, standard-output compatibility, FIFO cache, consumed-byte wipes, domain separation, unknown flags, nonce sizes, init-only personalization, null reseed additional input, reseed/stop wipes | Non-critical path only; not a proof of backtracking resistance for cached tails |
| `test/hash.c` | Picker behavior and complete SHA-512 seed, draw, and reseed | Does not characterize entropy |
| `test/hashmiss.c` | Concurrent and task callers: absent hash refuses seed, performs no HSM read, and warns once per start | Compile-time configuration case |
| `test/jitter.c` | Counter wrap, encoding, constant-delta and read-failure refusal, jitter-only seed, ADC combination, warning-before-ready, and double failure | Scripted counter, not physical jitter |
| `test/lifecycle.c` | Stop from other threads during ADC sampling, including two concurrent stop callers; draws rejected and no reseed or combiner warning after stop returns | Deterministic interleaving; low-level driver logs may still unwind |
| `test/sca.c` | Mask start fails before seed; masked HMAC matches RFC 4231 after seed; draws differ across reseed | Validates integration, not physical leakage |
| `hmac_drbg/test/vec.c` | Known-answer vectors, deterministic entropy, invalid requests, HSM-absent behavior | Does not validate an entropy source |
| `hsm/test/health.c` | Uniform input, bias, runs, refusal, sliding-window expiry and latch, non-consecutive failures, concurrent callers | Simulated samples; concurrency is checked with TSan separately |
| `test/soak.c` | Ten-second complete-combiner soak; draws, bytes, reseeds and host throughput reported | Simulated sources and host scheduler; not a target cycle benchmark |

From the kernel directory:

```sh
node config/test.js rng
MP_TEST_TSAN=1 node config/test.js rng
ASAN_OPTIONS=detect_leaks=0 MP_TEST_SAN=1 node config/test.js rng
```

Jitter-enabled firmware paths were also compile/link checked for ESP32-C6, RP2350, STM32F4, and a minimal STM32F1 image. These builds validate integration, not target entropy quality. Host tests are not linked into firmware and do not replace target characterization.

## Normative anchors

- **HMAC-DRBG:** NIST SP 800-90A Rev. 1, §10.1.2.
- **Entropy-source health tests:** NIST SP 800-90B, §4.4.
- **SHA-1/SHA-2:** FIPS 180-4.
- **HMAC construction:** RFC 2104; test vectors: RFC 4231.

Full official links and the implementation source map are in the **References** page. The standards define constructions and limits; local policy still controls reseed intervals, fallback usage, and the non-critical cache.

## Host performance measurements

Three runs of 3 s per configuration, with jitter off and a long period to isolate the draw-count policy. Rates are active throughputs after the first successful draw; the median and observed range are shown.

| Configuration | Median draws/s | Observed range | Relative to reseed 64 |
| --- | ---: | ---: | ---: |
| `COMBINE`, reseed 64 | 132 039 | 131 730–132 414 | 1.000× |
| `COMBINE`, reseed 256 | 135 658 | 135 261–135 702 | 1.027× |
| `COMBINE`, reseed 1024 | 136 717 | 136 541–136 828 | 1.035× |
| `FALLBACK`, reseed 64 | 133 186 | 133 164–133 716 | 1.009× |

**Default: reseed 256.** It gives a repeatable ~2.7 % host gain. Reseed 1024 adds only ~0.8 % over 256 while making fresh entropy four times less frequent, so it was not selected. Three confirmation runs after the change measured a **135 437 draws/s** median for the real default versus **132 502** with an override at 64 (**+2.2 %**), with reseed counts matching 256 and 64 respectively.

`COMBINE`, jitter off, and the existing HMAC Update path remain the defaults; fallback-only deployments can still select 64. Earlier draw-only measurements were only about 5 % faster than full runs, indicating that HMAC/locking/scheduler work dominates this host harness. The wipe-reduction experiment had no measurable benefit and was reverted.

### Tail-cache highlight

For 16-byte requests with reseed 256:

| Path | Active draws/s | Active MiB/s |
| --- | ---: | ---: |
| Strong, no cache | 134 973 | 2.06 |
| Non-critical, tail cache | 263 040 | 4.01 |

**~1.95×** for the non-critical path. This is a simulated-source host result for uniqueness-only workloads, **not** a target guarantee or a reason to use the non-critical API for secrets.
