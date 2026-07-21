# RUNLOG

## Baseline Run (Profile A & B)
- **Profile:** A.json
- **Delay:** 60 ms
- **Miss %:** ~30%
- **Overhead:** 1.0x
- **Changes/Why:** Initial naive baseline. No recovery mechanism, so every dropped packet directly translates into a missed deadline.

- **Profile:** B.json
- **Delay:** 60 ms
- **Miss %:** ~60%
- **Overhead:** 1.0x
- **Changes/Why:** Baseline on a tougher profile. Much higher loss rate and jitter immediately cause widespread failures.

## Run 1: Basic Piggybacking
- **Profile:** A.json
- **Delay:** 40 ms
- **Miss %:** 0.0%
- **Overhead:** 1.8x
- **Changes/Why:** Implemented basic piggybacking. Each frame `i` includes the payload of frame `i-1`. To stay under the 2.0x limit, piggybacking is disabled for `i % 10 == 0`. The delay could be significantly reduced because single packet drops are recovered immediately without waiting for an ARQ round trip.

## Run 2: Piggybacking + NACK
- **Profile:** B.json
- **Delay:** 40 ms
- **Miss %:** 12.5%
- **Overhead:** 1.85x
- **Changes/Why:** Profile B's 5% drop rate and larger jitter cause burst drops which piggybacking alone (N=1) cannot recover from. Implemented a NACK-based ARQ triggered by sequence gaps. However, with `delay_ms=40`, NACKs do not have enough time to complete the round trip, leading to misses.

## Run 3: Jitter Buffer and Modulo Logic Fix
- **Profile:** B.json
- **Delay:** 100 ms
- **Miss %:** 0.8%
- **Overhead:** 1.90x
- **Changes/Why:** Replaced dynamic map with a static circular array (size 1024) to reduce loop overhead. Modulo collisions handle out-of-order and wraparound cleanly using `(int32_t)(seq - expected)`. Increased delay to 100 ms to give the NACKs enough time (1 RTT) to recover burst drops. The receiver uses a strict sliding window and flushes in sequence.

## Run 4: NACK Grace Period & Loopback Throttling
- **Profile:** B.json
- **Delay:** 100 ms
- **Miss %:** 0.2%
- **Overhead:** 1.88x
- **Changes/Why:** Added an 8ms grace period to the NACK trigger to prevent false alarms due to jitter. This slightly reduced bandwidth overhead by eliminating unnecessary retransmissions. Limited flush batch sizes to 10 packets to prevent loopback OS buffer overflows during large recovery events. Lock it.
