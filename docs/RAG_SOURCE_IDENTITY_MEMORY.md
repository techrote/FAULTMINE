# Source identity with bounded hash staging

This is an implementation optimization in the Renaissance research branch. It changes no source bytes, canonical identity, engine/schema version, rendering policy or containment contract. The accepted one-shot SHA-256 implementation remains intact as an independent comparison path.

## Exact input bytes remain unchanged

`source_identity_hex` still validates canonical RGBA8 before hashing exactly:

1. ASCII bytes `FAULTMINE-SOURCE-RGBA8-v1`, without a terminator;
2. width as four little-endian bytes;
3. height as four little-endian bytes;
4. all normalized straight RGBA8 bytes, including alpha.

The previous implementation assembled an input-sized material vector, then passed it to a one-shot SHA-256 implementation that copied the material and grew its buffer for padding. A 64 MiB normalized image consequently required substantially more transient memory merely to establish its identity.

The optimized path passes three ordered byte spans—domain, eight dimension bytes, pixels—to `sha256_segments`. No input-sized material vector is built. The hash implementation uses a 64-byte staging array, an eight-word state and a fixed 64-word compression schedule. Its final digest and hexadecimal output have fixed size. Other callers of the existing one-shot APIs retain their original implementation.

## Segmented API contract

`sha256_segments(span<const span<const uint8_t>>)` returns the SHA-256 digest of the exact concatenation of its ordered spans. Segment lengths, counts and boundaries add no bytes to the message. Empty spans, including default null/empty spans, are neutral; an empty span list hashes the empty string. The API reads the supplied ranges synchronously and retains no pointers or external state.

The total byte count is preflighted before any message byte is read. A count beyond the unsigned 64-bit SHA-256 bit-length domain throws `length_error`. Full blocks are read directly from the current span. Partial blocks use the fixed staging array; final padding and the big-endian bit length are emitted there. All byte assembly, shifts and round additions use explicit unsigned integer operations. No host-endian reinterpretation or unsafe memory access defines the digest.

The public one-shot APIs and their implementation remain unchanged. In this initial optimization, only `source_identity_hex` uses the segmented API. Genome, recipe, score and receipt identities continue using their prior one-shot calls. There is no version bump because every identity byte remains the same.

## Qualification

`sha256_segments_tests.cpp` checks known SHA-256 answers, a million-byte message, empty input, empty segments, one-byte fragments, every two-part split for lengths 0..193, deterministic randomized splits around padding/block boundaries, and span ordering. Every split is compared with the retained one-shot implementation.

Source checks compare the new API to an independently assembled legacy source material buffer over 231 small canvas shapes. They retain the accepted FM-003 source golden, vary dimensions with identical flattened pixels, vary alpha, reject malformed stride, and verify independent Python/hashlib answers for 1080p and 64 MiB sources. ASan and UBSan exercise the full segmented hash/image implementation and this suite; leak detection is disabled for the cloud host, so this is not a leak-check claim.

The accepted one-shot function body is unchanged byte-for-byte. Its source-body SHA-256 before and after is `febac8f5548e1593c9ed52a8762402bbbc6c82c0136120a9c0326d0d4a0ab552`. Core determinism and score/cursor/authoring/trajectory suites are also relinked against the new source-hash implementation so existing identity and replay fixtures check the actual changed primitive. Integrated Windows qualification remains the separate release gate.

## Measured process memory and time

The developer probe in [`../examples/renaissance/source-hash-memory-probe.cpp`](../examples/renaissance/source-hash-memory-probe.cpp) fills a normalized byte pattern and measures only the identity call. The companion [`../examples/renaissance/source-hash-memory-review.py`](../examples/renaissance/source-hash-memory-review.py) runs three interleaved baseline/old/new samples per size in separate Linux children. It records `wait4` maximum resident size and independently verifies each hash using Python's standard library. The same probe source and compiler settings are used before and after; hash/image objects use GCC 14.2 `-O3 -DNDEBUG`, probe code `-O2`.

| Canonical source | Source bytes | Source-only median peak RSS | Previous hash median peak RSS | Segmented hash median peak RSS | Previous median hash time | Segmented median hash time |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1920×1080 RGBA8 | 8,294,400 | 9,600 KiB | 33,792 KiB | 9,600 KiB | 43.7413 ms | 30.9874 ms |
| 4096×4096 RGBA8 | 67,108,864 | 67,072 KiB | 263,552 KiB | 67,072 KiB | 529.290 ms | 264.747 ms |

At 64 MiB, the measured peak drops by 196,480 KiB. Segmented hashing falls within the source-only process peak at the measurement's page granularity; this does not mean the fixed staging arrays occupy zero bytes. Times are three-sample cloud measurements, not general real-time or Windows performance guarantees. The old 64 MiB samples ranged from 343.8 to 668.059 ms, so the raw samples are retained rather than treating one speedup ratio as universal.

The source-bank/history limits remain retained-byte limits. Score cursors, authoring transactions, image outputs, application caches and allocator overhead still contribute to process RSS. This focused change removes the hashing-specific proportional buffers; it does not claim that a 256 MiB retained bank implies a 256 MiB total process.

Raw samples, independent identities, compilation details, unchanged-body verification and focused test results are retained in [`audits/fault-renaissance-001/source-identity-memory-qualification.json`](audits/fault-renaissance-001/source-identity-memory-qualification.json). Both 1080p and 64 MiB source identities remain exactly those computed before optimization. Owner visual acceptance is unaffected and remains pending for the overall research branch.
