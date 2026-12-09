# Temporal measurements and native score studio v1

Status: additive experimental research, Draft/HOLD. These measurements do not
change genome, project, entropy, source, score or existing phenotype identities.
They do not admit new operators to a historical mutation population.

## Purpose and authority

The temporal analyzer describes a finite sequence of exact canonical RGBA8
frames. It records interpretable changes, availability, the exact observed
pixel identities, and a conservative payload admission estimate. It does not
rank artistic quality or substitute measurements for viewing the sequence.

Canonical pixels still come from the CPU pipeline. The existing score owns
initial conditions, clocks, ordered genome keys, source cuts and history
resets. Analysis never feeds back into that score or its operators. Neither
D3D11 presentation, timer frequency, paused previews, contact thumbnails nor
analysis cancellation changes canonical ticks.

The implementation is in `include/faultmine/temporal_analysis.hpp` and
`src/core/temporal_analysis.cpp`. The native controls are in
`src/platform/win32/score_ui.inl` and `temporal_studio_ui.inl`.
The accepted 48-component phenotype descriptor remains unchanged.

## Observation and replay contract

A `TemporalAnalysisSpec` declares a nonempty half-open range `[begin,end)`
inside `[0,4096)`, recurrence lag 1 through 8, RGB change threshold 1 through
255, luminance edge threshold 1 through 255 and phase threshold 1 through
65535. Defaults are range `[0,96)`, lag 4, RGB threshold 8, edge threshold
16 and phase threshold 8192.

The first observed frame is the explicit reference for damage, colour drift
and structural survival. A nonzero begin therefore means a local reference,
not an implicit copy of frame zero. The caller must already have performed
the canonical replay needed to produce that first frame. The analyzer has no
rendering, source loading or filesystem dependency.

`observe(frame,image)` accepts every frame in the declared range exactly
once, in increasing order. Missing, duplicate, reversed and out-of-range
frames fail. Dimensions, canonical format, row stride and storage size are
checked before measurement state changes. A rejected input preserves the
previous report and temporal state.

A partial report is useful and explicitly incomplete. Pausing simply stops
observations; resuming continues with the next exact frame. `reset()` keeps
the admitted allocation but discards all measurements, recurrence state and
reference state. A fresh replay and a reset/replayed analyzer produce the
same report bytes. A changed source or genome requires a new canonical
sequence and a fresh analysis; source custody is still the score/export
layer's responsibility.

Each observation includes the accepted normalized source-image SHA-256
digest of the output RGBA8 pixels, including alpha and RGB beneath zero
alpha. The implementation uses the unchanged source hash domain, dimensions
and bytes through segmented SHA-256, with no image-sized hashing copy.

## Exact metric definitions

All values are integers from 0 through 65535. For a nonnegative fraction
`a/b`, normalization is `floor((a*65535 + floor(b/2))/b)`. Differences,
counts and channel sums use bounded unsigned 64-bit arithmetic. A zero value
is a measurement; it never means unavailable.

Let `I` be the current image, `P` the preceding observation and `R` the
first observation. There are `N` pixels. RGB differences are absolute raw
byte differences, independently of alpha. Luminance is exactly
`(54*R + 183*G + 19*B + 128) >> 8`. A damage mask marks pixels whose maximum
RGB channel difference from the reference meets the inclusive RGB threshold.

| Metric key | Definition | Availability and limits |
| --- | --- | --- |
| `motion-energy` | Mean absolute RGB difference from the previous image, divided by 255. | Requires one preceding observation. This measures pixel motion or intensity change, not optical flow. |
| `changed-occupancy` | Fraction of pixels whose maximum RGB difference from the previous image reaches the RGB threshold. | Requires one preceding observation. |
| `damage-occupancy` | Fraction of pixels whose maximum RGB difference from the reference reaches the RGB threshold. | Available at every observation, including zero at the reference. “Damage” is a difference mask, not an aesthetic judgment. |
| `persistence` | Previously damaged pixels that remain damaged, divided by the previous damaged count. | Unavailable when the previous image has no damaged pixels. |
| `propagation` | Newly damaged pixels adjacent to any previously damaged pixel, divided by all newly damaged pixels. | Requires previous damage and new damage. Uses clipped four-neighbour adjacency: left, right, up, down. There is no boundary wrap or diagonal neighbour. It describes spatial adjacency, not proven causation. |
| `recovery` | Previously damaged pixels now below the reference-damage threshold, divided by the previous damaged count. | Unavailable when the previous image has no damage. |
| `recurrence` | 65535 minus normalized mean absolute luminance difference from the exact lagged observation. | Unavailable until the declared lag exists. A stationary sequence can score 65535. Equal-luminance colour changes can also score 65535; this is explicitly luminance recurrence. |
| `colour-drift` | Sum of absolute differences between current and reference RGB channel totals, divided by `3*N*255`. | Available from the reference. This measures mean colour movement, not every local colour rearrangement. |
| `structural-survival` | Surviving signed luminance edge energy at the reference's edge positions, divided by reference edge energy. An edge survives only with the same sign; its contribution is the smaller current/reference magnitude. | Reference horizontal and vertical adjacent pairs must have magnitude at least the edge threshold. No qualifying reference edges means unavailable. Reversed edges do not survive. It is a local edge measure, not semantic subject recognition. |
| `instability` | Absolute change between consecutive normalized motion-energy values. | Requires two transitions, hence three observations. |
| `reference-similarity` | 65535 minus normalized mean absolute RGB difference from the reference. | Available at every observation; reference is 65535. |
| `alpha-motion` | Mean absolute alpha-byte difference from the previous observation, divided by 255. | Requires one preceding observation. RGB underneath transparency is still measured separately. |
| `phase-delta` | Absolute change in normalized damage occupancy since the preceding observation. | Requires one preceding observation. A phase event is an inclusive comparison against the declared phase threshold; the name does not certify a physical phase transition. |

Each summary includes the number of available observations, rounded mean,
minimum and maximum. Unavailable observations are excluded from all four
summary calculations. Empty summaries serialize their three values as null.
A single scalar never combines these quantities into artistic quality.

## Bounds and memory accounting

Admission checks both a 64 MiB analysis payload ceiling and at most 512 Mi
pixel-frame visits. Lower caller-provided ceilings are supported; raising the
64 MiB ceiling is rejected. The declared range must end no later than tick
4095 inclusive. No image allocation or partial sequence acceptance occurs
before admission.

For `N` pixels and luminance recurrence lag `L`, the owned image arena is
`(12+L)*N` bytes:

- Initial RGBA and previous RGBA: `8*N`.
- Initial luminance and the exact `L`-frame luminance ring: `(1+L)*N`.
- Previous/current damage masks and current luminance: `3*N`.

The memory report separates retained images `(10+L)*N`, working images
`2*N`, one caller input image `4*N`, a fixed 160-byte allowance for every
declared frame record, an 8192-byte fixed control/hash workspace allowance
and a 4 MiB serialized JSON buffer plus its terminator. Their sum is the
admitted peak. The frame-record allowance is fixed across supported
compilers and checked against the C++ record size; it is not an ABI-dependent
receipt value.

Storage and record capacity are allocated once. Each observation reuses
the arena and cannot grow a history or image array. The recurrence ring
retains luminance, not unnecessary full RGBA images. Allocation capacities
are checked against the admission allowance. Reset does not allocate.

The conservative 1080p, lag-8, 96-frame estimate is 53,984,257 bytes including
input, records, workspace and the JSON buffer. The estimate is CPU payload,
not operating-system RSS: allocator bookkeeping and library object/stack
overheads are not a claim about process working set. The fixed allowance
covers the analyzer's bounded non-image control and hashing workspace.

The serializer validates the finite record range, dimensions, memory
estimate, availability/value domains, phase decisions, completion and
summary consistency. It reserves one bounded 4 MiB result buffer; larger
allocator capacity is rejected. It emits fixed field and metric order,
unsigned decimal values, lowercase output hashes, explicit nulls and one
final LF. This format is deterministic across chunking, timer schedules
and replay methods. It is a measurement record, not proof that untrusted
pixels came from the claimed score: independently replay the score and
compare every output identity and measurement.

## Native workflow

The Renaissance menu has a separate **Temporal corruption compositions
[Draft/HOLD]** submenu. The old macro order and command IDs remain unchanged.
The six new explicit compositions are excitable-glass, memory-erosion,
refractory-orchard, reconstruction-front, bitplane-tide and raster-relapse.

Select or load a source, choose a composition and use the ordinary operator
and parameter controls. Their choices, integer values and mutation locks
use the existing editor. The Score menu starts an editable 96-frame draft,
sets its duration, captures morph or hold keys at explicit timeline frames,
captures carried/reset source cuts and adds selected/all-operator reset
cues. Save the draft as an ordinary score. Preview freezes its score and
identified sources; Close restores the editable session.

Score playback retains the existing explicit frame transport and source
toggle. The inspector reports actual executed replay ticks and history
restarts. Seeking backward uses canonical reconstruction. Long seeks report
progress and allow Esc after a complete frame; this path still performs
CPU work on the UI thread.

**Analyze/resume** creates a separate admitted score cursor and a fresh
analyzer over the full score range. Each timer delivery advances exactly
one canonical frame. Windows chooses when timer messages are delivered;
it never chooses the semantic frame. Playback/scrubbing uses the existing
independent cursor, so preview-rate changes, pause and source comparison do
not alter the measurement stream.

**Stop** or **Esc** pauses after a complete observation. Resume continues
the retained analysis cursor. Each run has a fresh timer identity, so a
queued message from an older run cannot advance the resumed one.
**Clear disposable analysis** releases its histories, observations and
contact cache. Closing or reopening a score clears analysis state. Complete
analysis releases its replay cursor and retains only the bounded report
and presentation products. A failed replay stops explicitly and does not
pretend the partial report is complete.

The **Temporal measurements and comparison** submenu controls recurrence
lag (1, 2, 4 or 8 exact ticks) and RGB threshold (4, 8, 16 or 32 levels).
Changing either clears the dependent disposable cache. The inspector labels
unobserved frames and absent histories as unavailable and shows sample
counts, phase thresholds and memory admission. It states that measurements
do not judge artistic quality.

The contact strip progressively samples at most twelve evenly distributed
semantic frames, including both endpoints once complete. Cells use
192-by-128-or-smaller deterministic nearest-neighbour thumbnails and label
their exact frame numbers. **Pin A** retains a bounded presentation copy and
the exact chosen frame identity. Seek another frame and choose **A/B** for a
side-by-side view of pinned A and current B, each labeled with its semantic
frame. Comparison views visibly state that they are presentation
thumbnails. Source toggle returns to the exact normalized source. Canonical
still and sequence exports always use the current exact CPU frame/score;
contact and A/B pixels never replace the authoritative result.

**Save score-bound measurements** writes a new UTF-8 JSON file containing the
full score identity, conservative combined peak and deterministic core
report. Existing files are refused. Unicode paths use the native wide path
dialog and filesystem path handling. The report can be partial; completion
and every availability count remain explicit. Analysis files are disposable
evidence, while the saved score, source identities and ordered trajectories
remain authoritative.

## Native combined admission and responsiveness

Before allocating the independent replay cursor, the native route adds both
score cursor peak pixel estimates, analyzer peak, existing current/saved
session pixel snapshots, draft source bank, retained generated-source
provenance bytes, renderer CPU upload copy, a 16 MiB presentation reserve and
the two bounded serialized plan allowances. An operation exceeding the
512 MiB combined CPU pixel/analysis admission is rejected explicitly.
Private-field bytes are already included in retained-history bytes and are
not counted a second time.

The presentation reserve bounds the twelve small thumbnails, pinned A,
contact image, A/B assembly, replacement/upload copies, inspector strings
and the score-bound JSON wrapper. No sequence-sized full-resolution
presentation cache is retained. The combined estimate reports these
declared payloads; it does not claim to include GPU allocations, OS memory,
allocator bookkeeping or every STL metadata allocation in a score plan.
Score plan counts and serialized sizes remain separately bounded by their
existing contract.

One slow canonical frame can still delay the native message loop. Analysis
never adds a whole-sequence loop to a single timer event, never drops a
semantic frame, and never substitutes a proxy for a requested exact
measurement. Cancellation is observed between completed frames.
The existing synchronous score export and long-seek routes retain their
documented per-frame progress and cancellation behavior.

## Fixtures and qualification responsibilities

`tests/temporal_analysis_tests.cpp` exercises constructed, independently
understandable controls:

- A three-pixel advancing front, persistence, recovery and exact normalized
  values; distant and diagonal changes do not count as four-neighbour spread.
- Stationary sequences, lag warm-up, absent reference edges, edge inversion,
  half-strength structural survival and collapse/recovery.
- Alpha-only changes, RGB beneath zero alpha and equal-luminance colour
  changes, making the recurrence limitation executable.
- Nonzero reference ranges, reset equivalence, interrupted/resumed
  observations, malformed stride/size/dimensions, ordering errors and
  unchanged prior reports after rejected inputs.
- Inclusive memory boundaries, one-byte-short admission, duration/work
  ceilings, illegal parameters and output-buffer accounting.
- Invalid completion, unavailable values and altered aggregate records
  rejected by canonical serialization.
- Actual finite-history CPU sequences measured by streamed replay,
  independent prefix replay and an independent ScoreCursor; serialized
  reports must be byte-identical.

`--fixture-json` emits the analytical advancing-front report for a
separate-language oracle.

The existing actual Win32 score self-test is extended to execute native
analysis commands/timer routing, pause/resume and stale timers, independent
scrubbing, exact reference-report comparison, contact/A-B D3D presentation,
Unicode report writes and cache/configuration controls. It also selects a
new temporal composition, edits its parameter through ordinary Win32 editor
controls, authors morph/reset cues, resets/seeks its score, analyzes a
sequence and exports/verifies/reopens the result.

The native self-test must run on the integrated Windows build. A portable
core build or a screenshot does not establish that native workflow.
Automated native evidence is separate from physical owner review of
responsiveness, image motion, readability and artistic usefulness. The
candidate remains Draft/HOLD until those admission requirements are met.

## Continuing a reopened score or trajectory

**Edit draft**, also available as **Continue score as editable manual draft**
in the Score menu, takes an immutable copy of the opened score and its
identified source bank. It selects the existing key at or immediately before
the displayed frame. The ordinary editor then edits that key's genome at
its exact authored tick. Its parameter controls and mutation locks remain
available. **Replace existing key at current frame** replaces precisely that
key; it never inserts a new key implicitly or changes outgoing transitions,
source cuts or reset cues. The complete score's compatibility and captured
locks still apply. Begin and append retain their old behavior.

The ordinary editor preview shows the selected stack. **Preview draft**
reconstructs the complete authored score and its carried/reset histories.
The status states this distinction. Saving requires a new filename and does
not overwrite the original bundle. An unchanged adopted copy, or an edit
that exactly cycles back to an ancestor score, is not published as a new
manual continuation; make an explicit change or retain the original.

`ScoreAuthoringModel::adopt_score` validates the complete score and every
normalized source identity before copying. It preserves the previous draft
on malformed records, missing/mismatched pixels or rejected bounds. Its
current retained bank, any separate caller bank and one candidate bank
must fit a 512 MiB pixel-copy admission. An aliased caller bank is counted
once. The model retains an immutable immediate parent score snapshot and
identity, containing source references rather than another image bank.
`replace_keyframe` validates the complete candidate before committing;
invalid typing, topology, root/lock incompatibility or a nonexistent exact
key leaves score, revision and parent identity unchanged.

The native continuation path performs a wider 512 MiB admission before
making these copies. It includes active cursor peak, current and saved
editor images, the old draft bank, candidate bank, new editor/renderer
copies, generated-source provenance copies, the presentation reserve and
a 128 MiB bounded allowance for manual score/proof copies and serialization.
It then releases disposable analysis state. Parent documents reference the
single unified child source bank; they never retain independent
full-resolution parent source banks. The existing analysis admission also
includes any retained manual-document payloads. These estimates remain CPU
payload admissions rather than claims about OS/GPU or STL allocator
overheads.

### Durable manual origin contract

A copied and edited trajectory is a manual score. Its old typed mutation or
morph proof remains attached to the exact old parent, rather than being
relabelled as a proof of the manually edited child.

The ordinary `.fmscore` format is unchanged. A manual child has these
separate, locally derived companion paths:

- `piece.manual-origin.json`: fixed version-1 receipt binding the child
  identity and ordered ancestor score/proof identities.
- `piece.manual-parent-0.fmscore` through at most
  `piece.manual-parent-7.fmscore`: exact canonical score snapshots, oldest
  ancestor first and immediate parent last.
- Optional `piece.manual-parent-N.trajectory.json`: the original typed
  proof of that exact ancestor, with its original ordered parent genomes.
- The existing `sources/<identity>.bmp` bank: one owned image per child bank
  entry. Every ancestor source list must remain a prefix of the next
  ancestor/child bank, so all parent pixels have exact identified ownership
  without duplicate retained banks.

The receipt format is `faultmine-manual-score-origin`, version 1.
`child_score_identity` names the complete child score.
`ordered_ancestors` contains records with `index`, `score_identity` and
`trajectory_identity` (null when that parent has no typed proof). Paths are
derived from the chosen child path and fixed bounded indices; no stored
path can redirect reads.

There must be one through eight ancestors and at most 16 MiB of canonical
parent-score/proof document payload. Duplicate identities and cycles back
to the child are rejected. A ninth continuation is refused explicitly.
Existing manual ancestry is retained when another edited generation is
saved. This is a declared sequence of deliberate manual continuations,
not a fabricated deterministic mutation recipe.

Load parses and validates every parent score and original typed proof,
requires exact canonical parent/proof bytes, checks source-bank retention
and compares the entire expected canonical receipt. Missing parents,
gaps, extra ninth parents, orphan proofs, changed child/parent bindings,
changed proof bytes, unsafe links and oversized records are errors.
Without these companions, the previous score/load/save/receipt bytes
remain unchanged.

Saving validates first, materializes sources and parent records, writes
the child-bound origin receipt and publishes the child score last.
Resume and verify compare every retained byte. The original selected
bundle is never rewritten. A manual score review includes its origin
identity in its plan/manifest and carries all ancestor snapshots/proofs;
`FAULTMINE-score render --score FILE.fmscore --out DIRECTORY --verify`
performs read-only exact verification against a previously exported
matching range. `inspect --score FILE.fmscore` reports the validated
ordered manual ancestors. New source cuts preserve normalized identities;
source-origin ledgers are retained only while they still describe the
complete bank, and a destination with unrelated source provenance is
refused.

### Failure cleanup and evidence

The research writer now owns each newly created `.part` reservation and
its exclusively created `bytes` payload through a scope guard. File and
directory identities are captured using native handles or inode/device
identities. On caught write/close/commit failures, cleanup removes only
that still-owned payload and its still-owned empty directory. It never
recurses into the reservation, follows a replacement link, removes an
unrelated injected entry or clears a pre-existing stale reservation.
Successful publication keeps its existing atomic no-overwrite or explicit
checkpoint-replacement behavior and unchanged output bytes.

The portable authoring tests exercise reopened-score adoption, exact-key
replacement, source tamper, type/lock failures, immutable old previews,
no-op revisions, self-adoption accounting and another saved generation.
The research IO tests retain the old stale-reservation refusal and add a
forced commit failure against a nonempty directory, requiring both original
contents and cleanup of the newly owned reservation. They also cover
Unicode manual forks, exact typed-parent preservation, receipt/proof/source
binding failures, missing/oversized/unsafe parent records, cycles and eight
ancestor limits, interrupted publication, relocation and byte-exact manual
sequence verification.

The Win32 score self-test additionally opens an actually saved typed
trajectory, continues its existing key through ordinary parameter controls,
uses Replace, saves a Unicode manual fork, reopens/seeks/independently
replays/exports/verifies it, and repeats a second edited generation. These
new cases require their own integrated Windows result; the earlier native
analysis qualification does not stand in for them.
