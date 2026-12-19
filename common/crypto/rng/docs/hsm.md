# {{phi.label}}

{{prose phi.description}}

## Read path and serialization

```mermaid
graph TD
  A[RNG combiner] --> B[mp_crypto_hsm_entropy]
  B --> C[Take dedicated HSM pool]
  C --> D[mp_arch_hsm_entropy]
  D --> E{RCT and APT pass?}
  E -->|yes| F[Record success in eight-read window]
  E -->|no| G[Wipe output and record failure]
  F --> H{Three failures in window?}
  G --> H
  H -->|yes| I[Latch source until system reset]
  H -->|no| J[Return read result]
  I --> J
  J --> K[Release HSM pool]
```

[[mp_crypto_hsm_entropy()]] is the common health-tested boundary. [[mp_arch_hsm_entropy()]] is the series or MCU implementation. The dedicated HSM pool serializes the architecture read, startup flag, RCT/APT state, and failure window. Application random bytes come from [[mp_crypto_rng_bytes()]], not directly from this interface.

The first successful public read also runs the tests over 1024 discarded start-up bytes before returning entropy. A startup attempt counts as one outcome in the public failure window.

## Health tests

Every byte passes through the SP 800-90B section 4.4 tests implemented in `hsm.c`:

| Test | Current cutoff | Assumption |
| --- | ---: | --- |
| Repetition count | 21 identical consecutive bytes | One bit of min-entropy per byte, alpha = 2^-20 |
| Adaptive proportion | 311 occurrences in a 512-byte window | Same entropy assumption |

The repetition and proportion state persists across reads. The tests use constant-time helpers and do not branch on sample values. A failed read wipes the output.

These tests detect a stuck or strongly biased block. They do not estimate delivered min-entropy and do not prove that the block is a true random source. The proportion test tracks the first value of each window, and the cutoffs rely on the stated entropy assumption.

## Sliding failure window

The last eight public read outcomes are kept in a circular window. Three failures within that window latch the source until system reset:

- successes are recorded but do not reset older failures;
- a failure expires only after eight newer outcomes have evicted it;
- eight successful reads therefore clear old failures naturally;
- non-consecutive failures can latch the source;
- `mp_crypto_rng_stop()` and `mp_crypto_rng_start()` do not clear the HSM latch.

Once latched, later calls wipe the output and return `FALSE` without reading the accelerator.

## Explicit combiner read

The running combiner calls [[mp_crypto_hsm_entropy()]] directly for `algo->size` bytes on each attempt and concatenates the result with other healthy sources. With SHA-256, that is 32 bytes per attempt. The initial nonce is four clock bytes for the strong context; the non-critical context appends one domain-separation byte (`0x01`), not an HSM nonce.

The generic DRBG interface still supports a null entropy pointer for other callers: [[mp_crypto_hmac_drbg_init()]] then reads one digest plus half a digest of nonce, and [[mp_crypto_hmac_drbg_reseed()]] reads one digest. The running combiner does not use that convention.

## Current target reality

In this checkout, the only architecture implementation found for [[mp_arch_hsm_entropy()]] is the ESP32-C6 port. It wipes the requested output and returns `NO`: the port does not implement the SAR ADC entropy sequence needed by the LP RNG register, and boot leaves the radio stopped. The C6 port also lacks the `MP_ADC_CHANNEL_TEMP` fallback, so it remains unready unless another healthy source, such as explicitly enabled jitter, is available.

Host tests simulate uniform, biased, stuck, and refusing blocks, sliding-window failures, and concurrent callers. They validate the common logic, not the electrical behavior of a target RNG peripheral.
