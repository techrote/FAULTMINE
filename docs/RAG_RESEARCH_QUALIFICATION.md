# Research tool qualification

The score and exploration campaign tools have two complementary checks. Native
verification replays canonical CPU output from the retained source, genome or
score, semantic frame, and request. The Python review verifier independently
checks the exported pixels, descriptors, provenance bindings, and presentation
records. Neither check admits artwork or substitutes for owner visual review.

## End-to-end regression harness

Run after building both research tools:

```sh
python tests/test_research_tools.py \
  --score build-recovered/FAULTMINE-score \
  --explore build-recovered/FAULTMINE-explore \
  --report /tmp/faultmine-research-tools.json
```

On Windows, pass the corresponding `.exe` paths. The harness uses only Python's
standard library. It creates a unique temporary directory, writes its own two
32 by 24 pixel RGBA8 inputs, and removes only that directory at completion.
`--work DIRECTORY` selects the temporary parent; `--keep` retains the fixture
for diagnosis. Reports must live outside the disposable fixture directory.

The bounded suite performs 102 checks through 119 CLI invocations. It covers:

- Identical entire campaign directories from one and four workers, including
  genomes, source, BMPs, reference frames, checkpoint, projects, derivation
  records, navigator manifest, and HTML.
- A three-receipt interruption within a four-member epoch, exact resumed output,
  repeated complete resume, and a simulated interruption after candidate files
  were written but before their checkpoint receipt was persisted.
- Ordinals crossing JavaScript's exact integer limit. The last specimen remains
  the decimal string `9007199254741001`; ordered parent references retain their
  full integer precision.
- Recomputed checkpoint digests containing false pixel or descriptor
  observations. Fresh CPU replay rejects both before retained files change.
- Changed campaign source, BMP, and evaluation sidecar; request overrides;
  output collisions; invalid dimensions, counts, axes, constraints, distance
  weights, directions, duplicate flags, missing values, and resource budgets.
- Partial score export, exact resume, idempotent completed resume, and an
  interruption between writing a frame BMP and its receipt.
- A score subrange whose BMPs and receipts exactly equal those same frames in
  the full export, proving that earlier semantic history is replayed.
- Ordered duplicate source inputs `A, B, A`. The source bank contains two
  unique images while the repeated source cue remains `[0, 1, 0]` and the
  rendered schedule remains `[0, 1, 0, 0, 1, 0]`.
- The paired `ghost-cut` and `ghost-reset` definitions differ only in the
  source-cut history flag. Pixels agree before the cut and first differ at
  frame four of the eight-frame fixture.
- Native verification leaves all package file contents and modification times
  unchanged. Mutated sources, frame BMPs, receipts, or retained range requests
  fail without rewriting retained files.
- A self-consistent changed score BMP with recomputed pixel and frame hashes
  passes the independent consistency inspection and fails fresh CPU replay.
  This explicitly distinguishes receipt consistency from canonical truth.
- Exact source-ledger and original-image preservation, independent replay of
  all five procedural patterns with a maximum unsigned 64-bit seed, repeated
  original records, and a Python-authored crop/tile/mirror/channel fixture
  accepted and replayed by the native loader.
- Changed source recipes, transforms, originals, or ledger whitespace; missing
  ledger/original files; unlisted originals; unrelated destination provenance;
  and an output budget that fits the score alone but rejects its additional
  provenance before creating the destination.

The harness records executable hashes before the run and rejects a build that
changes during qualification. Its small fixture is suitable for routine CI;
its elapsed time is not a performance claim for full-resolution artwork.

## Independent package inspection

```sh
python scripts/verify-research-review.py PATH_TO_REVIEW \
  --kind campaign --native PATH_TO_FAULTMINE_EXPLORER \
  --report REPORT_OUTSIDE_REVIEW.json

python scripts/verify-research-review.py PATH_TO_SCORE_EXPORT \
  --kind score --native PATH_TO_FAULTMINE_SCORE \
  --report REPORT_OUTSIDE_REVIEW.json
```

The default `--kind auto` recognizes a retained campaign checkpoint, otherwise
it expects a completed score export. Partial campaign exports are inspectable;
partial score exports intentionally have no completion manifest and are not
reported as completed review packages. For a selected score subrange, optional
native verification automatically uses its retained begin and end frames.

Inspection is read-only. Reports cannot be written inside the inspected review
directory. Relative artifact paths are constrained to portable path components
and must resolve inside the package; individual files cannot be symlinks. JSON
documents have an 8 MiB ceiling and duplicate fields are rejected. BMPs have a
64 MiB decoded byte ceiling, inspected files are limited to 8192, and total
unique image pixels default to 64 Mi pixels. `--max-pixels` may raise the total
inspection allowance up to 512 Mi pixels.

The verifier reconstructs the exact canonical RGBA8 V4 BMP header and decodes
bottom-up BGRA storage independently. It hashes normalized top-down RGBA pixels
using the engine's explicit source identity domain. For campaigns it computes
all 48 integer descriptor components independently, including temporal change
against each specimen's explicit reference image. It also reconstructs named
axes, transparent distance components, constraints, archive bins, geometric
representatives, canonical genome identities, project source bindings, locks,
fixed scaffold fields, and ordered parent derivation references. It verifies
the navigator's full inspectable request against its checkpoint, including
presentation conversion of large integers to decimal strings.

For scores it checks the unique normalized source bank, ordered source cues,
keyframe genome identities, per-frame source choice, normalized output pixels,
standalone and embedded receipts, and domain-separated frame binding hashes.
When the render plan declares generated-source provenance, it verifies the
exact ledger-byte hash, original identities, complete source-bank coverage,
closed origins namespace, all five source generators, and every direct
crop/scale/tile/mirror/channel transform. Generator and transform replay also
share a bounded `--max-pixels` work allowance, independent of the decoded image
allowance. The native ledger's 64-origin, 256-transform, 128 MiB generation,
and 512 MiB transform limits apply before this independent replay starts.
It does not implement the C++ fault operators. The `fresh_cpu_replay` field is
therefore false unless `--native` invokes the corresponding authoritative tool
successfully. Hashes provide identity and consistency, not authenticity.

## Recorded evidence

`docs/audits/fault-renaissance-001/research-tools-qualification.json` records
the portable Release run, exact executable and verifier hashes, all check
results, and command diagnostics. The run passed all 102 checks. Separate
actual-gallery inspection also passed for the 32-candidate 384 by 256 campaign
and the authored 48-frame score, with native fresh replay enabled.

The score player and exploration navigator have separate browser audits under
the same audit directory. Native Windows CI and owner visual acceptance remain
separate gates; these records do not claim physical Windows review or artistic
admission. The source-pattern and provenance admission checks use additional
bounded inputs; the largest normalized source fixture is 128 by 96 pixels.
