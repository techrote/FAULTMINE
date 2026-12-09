# Temporal exhibition contract 1 — experimental / Draft / HOLD

`FAULTMINE-temporal-exhibition` constructs ten explicit manual continuations of
the edition 2 temporal campaign. It changes no operator, genome, entropy,
mutation, score, or pixel-authority semantics. Canonical pixels are authored by
the existing CPU score renderer. The new catalogue and provenance documents are
an experimental delivery contract and do not admit new production defaults.

## Catalogue and authoring meaning

| Child directory | Immediate original parent | Ticks | Manual operation |
| --- | --- | ---: | --- |
| `01-vault-ignition-extended` | `01-vault-ignition` | 192 | Rescale explicit timeline placements |
| `02-vault-attrition-extended` | `07-vault-attrition` | 192 | Rescale explicit timeline placements |
| `03-terrace-relapse-extended` | `09-terrace-relapse` | 192 | Rescale explicit timeline placements |
| `04-city-excavation-extended` | `18-city-excavation` | 192 | Rescale explicit timeline placements |
| `05-photograph-ignition` | `01-vault-ignition` | 160 | Rescale placements and select photograph |
| `06-photograph-attrition` | `07-vault-attrition` | 160 | Rescale placements and select photograph |
| `07-photograph-reconstruction` | `08-ramp-reconstruction` | 160 | Rescale placements and select photograph |
| `08-photograph-bitplane-morph` | `15-spectral-bitplane-morph` | 160 | Rescale placements and select photograph |
| `09-terrace-raster-control` | `09-terrace-relapse` | 96 | Disable memory reconstruction, retain raster dynamics |
| `10-vault-neutral-control` | `07-vault-attrition` | 96 | Disable memory reconstruction, yielding the neutral source |

There are 1,600 exported frames in total. Every original key, source cue, and
explicit reset frame is placed at
`floor(frame * (new_frames - 1) / (old_frames - 1))`. Key transitions, parameter
values, instance addresses, clocks, source sampling periods, and mutation locks
are preserved. Controls set only the enabled flag of each
`temporal.memory-reconstruction` instance to false at every key. The 96-tick
controls are duration matched to the actual 96-tick edition 2 parents.

Operator clocks continue to count ordinary semantic ticks. A longer envelope
therefore gives a fault more updates before reaching its next authored state;
it is not equivalent to playing the original sequence more slowly. Exact final
key genomes do not guarantee the same final pixels or complete recovery.

Photographic works preserve the parent's ordered source bank as an exact
prefix. The supplied photo is appended only when its normalized identity is
absent; an existing identity reuses its original index. A single hold cue at
tick zero selects that index and explicitly resets history. The original cue
schedule remains present in the retained parent score. The command accepts any
bounded canonical RGBA BMP with the campaign canvas; the published NASA image
and its credit are one particular pinned campaign input, not a hardcoded engine
restriction. No external image decoder or malformed-codec laboratory is called.

## Exact parent custody

Every child uses the additive `ManualScoreOrigin` contract from research IO.
`piece.manual-origin.json` binds the child and each chronological ancestor by
identity. `piece.manual-parent-N.fmscore` preserves each original parent score;
any typed morph/excavation proof remains beside its matching ancestor as
`piece.manual-parent-N.trajectory.json`. The child has no typed trajectory claim.
The renderer validates the complete ancestry and original derivations before
export. Ancestors resolve their sources from the child's preserved bank.

`exhibition-operation.json` records the manual operation, original and new
durations, exact frame-map formula, unchanged operator clocks, photo index or
null, source-prefix length, and sorted disabled memory instance addresses.
The immutable root plan binds the exact parent campaign plan bytes, normalized
photo identity, canonical photo file bytes, child scores, ordered source banks,
manual-origin receipts, and operation documents. Reusing or relocating identical
inputs does not change these identities.

Parent intake needs `campaign.plan.json` and the six required original
score/source/proof bundles. Parent exported frame caches, contact sheets, and
campaign summary files are unnecessary. Existing manual ancestors are retained
within the unchanged eight-ancestor and 16 MiB document/proof bounds.

## Admission and memory ownership

All ten scores, sources, timelines, history declarations, descriptors, and
campaign resources are preflighted before the output directory or writer lease
is created. The global ceilings are 512 Mi pixel-operator visits, 1 GiB declared
output, and 512 MiB combined pixel payload plus explicit metadata reserve.
The ordinary eight-slot, 64 MiB per-operator, 256 MiB aggregate retained-history,
4,096-tick, and pipeline work limits remain unchanged.

The tool owns one deduplicated source pool. Only the current export materializes
its ordered bank; it is released before descriptor/contact processing. With
`F = width * height * 4`, each work admits:

- Import: the largest original source bank, `3F` for simultaneous checked
  source/photo buffers, and a 16 MiB metadata reserve, in addition to the pool.
- Export: the materialized bank, conservative score-cursor peak, `2F` for BMP
  encoding/comparison, and the metadata reserve.
- Postprocessing: the complete temporal-analyzer estimate, `36F` for a
  twelve-frame contact image plus encoded/existing comparison bytes, and the
  metadata reserve.
- Combined peak: pool payload plus the greatest import/export/postprocess
  estimate. Per-work diagnostics expose source, retained, private-field,
  working, cursor, analyzer, contact, and combined bounds separately.

These are admitted pixel payloads and bounded metadata reserves, not measured
process RSS. Score key/source/cue/parameter and cursor-plan object limits still
apply. Canonical authored score/proof/operation documents across the prepared
catalogue are separately limited to 16 MiB. Parent plan input is limited to
256 KiB. Canonical bitmap input is size checked against its declared canvas
before decoding. Malformed, changed, oversized, missing, or symlinked immutable
inputs fail before export.

The qualified 384×256 exhibition declared 251,658,240 pixel-operator visits,
715,946,516 output bytes and a 38,705,153-byte combined payload/reserve peak.
It stored 689,836,012 bytes across 3,380 files. These figures describe the actual
qualified campaign; they are not GPU timings or owner physical performance.

## Run, interrupt, relocate, reopen, verify

```text
FAULTMINE-temporal-exhibition --campaign EDITION2 --photo PHOTO.bmp --out EXHIBITION
FAULTMINE-temporal-exhibition --campaign EDITION2 --photo PHOTO.bmp --out EXHIBITION --resume
FAULTMINE-temporal-exhibition --campaign EDITION2 --photo PHOTO.bmp --out EXHIBITION --verify
```

Create requires a new or empty directory. `--stop-after N` bounds delivered
frames per work in that invocation and leaves an explicit incomplete export.
SIGINT cancels at a safe frame/analysis boundary and releases owned leases and
temporary reservations. Resume replays exact history from tick zero and compares
already present bytes before adding missing files; it never silently repairs a
changed source. All existing child source files are preflighted before any
resume write. Active or interrupted writer leases are reported explicitly.

Read-only `--verify` replays every score and recomputes all contacts and analysis
without writing. Each work also opens through ordinary `FAULTMINE-score inspect`
and `render --score piece.fmscore`; its initial `stack.fmproj` selects the actual
initial source, including the photograph. The score carries the full temporal
composition and manual provenance. These CLI tests do not certify native UI or
physical owner interaction; native admission remains a separate gate.

## Independent verification and evidence

```text
python scripts/verify-temporal-exhibition.py EXHIBITION --campaign EDITION2 --report OUTSIDE.json
python scripts/verify-temporal-exhibition.py EXHIBITION --campaign EDITION2 --native FAULTMINE-temporal-exhibition --photo PHOTO.bmp --report OUTSIDE.json
python tests/test_temporal_exhibition.py --exhibition FAULTMINE-temporal-exhibition --temporal FAULTMINE-temporal --score FAULTMINE-score --report OUTSIDE-TESTS.json
```

The Python verifier reconstructs every manual child from its retained parent,
checks canonical sources and procedural parent recipes, preserves ordered proof
bindings, independently evaluates per-frame genome identities, and checks every
frame/receipt and contact tile. It recomputes all thirteen temporal metrics from
every full-resolution frame, including unavailable-history nulls and summaries.
NumPy is optional acceleration of the same integer reference formulas. Morph
derivations are independently replayed; original excavation addresses and
bindings are checked, while their mutation algorithm replay remains a separately
reported native check. The verifier does not claim to render fault operators.

The full photographic campaign passed independent verification of all 1,600
frames and 157,286,400 metric pixel-frames in 34.154192 seconds, with evidence
manifest SHA-256
`ba8c38a1b87eedf7438c9c0c8755687be2c3bd80b4e5e272a29047881dc19324`.
Separate fresh CPU replay verified all 1,600 frames in 59.807 seconds including
file comparison and analysis. Linux focused qualification passed 65 checks and
30 commands in 12.205786 seconds. It covered real interruption/resume, Unicode
relocation, changed and missing sources, retained typed proofs, source-index
reuse, global preflight failure, exact reopened seek, sidecar/metric/contact
corruption, writer leases, and outside-bundle report enforcement. The first
focused attempt encountered real ENOSPC while preparing a test input; temporary
cleanup ran, disposable caches were released, and the complete suite was rerun
without changing assertions or resource ceilings.

The real SIGINT and symlink-injection branches run only on POSIX. Windows uses
the same bounded `--stop-after` interruption/resume, custody, canonical replay,
and corruption checks; this suite does not claim to test Windows console-signal
delivery. Native Cancel-button interaction and physical owner testing remain
separate requirements. The new source passed strict GCC C++20 compilation with
conversion warnings treated as errors; Windows qualification is reported by the
supervising parent's actual hosted gates, not inferred from the Linux run.

## Contact review and remaining admission

Actual exported contacts support different readings. Extended vault attrition
shows repeated collapse and partial reconstruction; its final selected tile is
dense fragmentation, not complete recovery. Photographic attrition transfers
that vocabulary into terrain islands and displaced Earth fragments.
Photographic bitplane morph forms triangular/ray-like delamination around Earth,
with coloured surface speckle as a secondary texture. Regional reconstruction
makes the authored ellipse boundary conspicuous and visibly returns toward the
source; it is useful as a controlled process study. These are observations of
the twelve-frame contact sheets, not claims of playback or native usability.

Descriptor values measure motion and persistence without certifying artistic
quality. Selection requires full-sequence viewing and owner judgement. Windows
Debug/Release packaging, exact-source portable verification, native controls,
and physical owner performance remain the supervising parent's admission gates.
