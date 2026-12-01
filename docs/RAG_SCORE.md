# Authored scores: deterministic changing genomes with finite memory

Status: additive Renaissance second-wave research; score schema1, score policy1, existing engine contract1. Draft/HOLD. This contract defines canonical CPU results, not owner artistic acceptance or physical Windows playback qualification.

## Purpose and compatibility

A score lets compatible genomes change over semantic frames while the operators retain their actual earlier input/output histories. It closes the first-wave limitation where each point of a morph trajectory was rendered independently and therefore could not carry the preceding point's corrupted memory.

The score owns no new fault algorithms. It invokes the ordinary registered CPU executors with an evaluated ordinary genome and explicit global frameN. It owns a bounded private state array for that replay. The old `render_pipeline`, `render_pipeline_at_frame`, and `render_pipeline_sequence` implementations are unchanged, as are existing genome/project identities and first-wave foundry recipes.

A score containing one fixed source, one held genome, and no later resets produces exactly the existing pipeline's frame bytes within the score's resource limits. Its **score frame identity** is nevertheless separate: a changing score cannot be reconstructed by taking only its frameN genome and independently rendering that genome atN. Earlier parameter values, source choices and reset cues remain semantic inputs.

## Score contents

The pure core interfaces are in `include/faultmine/score.hpp`; implementation is `src/core/score.cpp`.

| Field | Meaning |
| --- | --- |
| `schema_version` | Persisted score schema, currently1 |
| `policy_version` | Authored replay and interpolation contract, currently1 |
| `engine_contract_version` | Existing CPU engine contract, currently1 |
| `frame_count` | Finite duration; valid frames are `[0,frame_count)` |
| `sources` | Ordered unique normalized source identities and canvas dimensions |
| `keyframes` | Ordered compatible ordinary genomes, their frame positions and outgoing transition policy |
| `locks` | Whole-operator and individual-parameter protections, anchored to the first keyframe |
| `source_cues` | Explicit finite source-sequence selections and cut/reset decisions |
| `reset_cues` | Explicit all-operator or targeted history resets |

Source pixels are supplied as an ordered span of validated `ImageBuffer` objects. Source paths, file timestamps, decoding timing and transport filenames have no canonical meaning. All sources must have identical dimensions. Each entire bank entry is identity-checked before rendering, including entries that the requested prefix has not sampled yet. An altered or reordered bank is rejected.

The core does not decode video, depend on an external codec, fetch files, or generate a source implicitly. A bundle may retain original-source and normalized-transform recipes separately; score source identities always bind the exact normalized pixels actually sampled.

## Compatible genome keyframes

The first keyframe is at0. Subsequent positions strictly increase and lie inside the finite duration. All keyframes must preserve the first genome's root seed, ordered operator instance IDs, type IDs, type versions, parameter names and parameter kinds. Topology edits and implicit seed interpolation are rejected. Parameters and enabled flags may change when not locked.

Each keyframe declares its outgoing transition:

- `hold`: use this exact genome until the next keyframe's frame; switch to the next genome at that frame.
- `morph`: reuse exploration policy1's exact `morph_genomes` behavior between this and the next genome. For segment `[A,B]`, frameN uses numerator `N-A` and denominator `B-A`.

The final keyframe must declare `hold`; it persists through the end of the score. There is no unspecified outgoing transition.

Ranged signed and unsigned numeric genes interpolate rationally. For unsigned endpointsa,b, the distance step is `floor(abs(b-a)*n/d)` and is applied in the direction ofb; the implementation divides before multiplying to cover the complete uint64 range without overflow. Signed values use the existing monotonic unsigned encoding, including INT64_MIN and INT64_MAX. This is integer interpolation with truncation toward the starting endpoint, not floating-point interpolation or rounding to the nearest number.

All other genes—including bitmasks, colours represented as packed words, strings, booleans and enabled flags—switch when `2*n >= d`. The score deliberately inherits the established typed distinction instead of treating every numeric storage value as continuous. Operators with cross-parameter constraints may still reject a particular interpolated combination; such failures report the exact score frame and operator. The renderer does not silently repair an invalid intermediate genome.

Locks must reference existing primary genes. Duplicate locks are rejected. Every keyframe must already agree with the first keyframe on each locked value; a conflicting authored keyframe is rejected rather than silently overwritten. A whole-operator lock includes the enabled flag. Lock serialization sorts instance IDs and parameter names; the order in which a caller supplies equivalent locks does not alter identity.

## Global time and source sequencing

Every CPU temporal executor receives global frameN. A source cut or a history reset does **not** changeN, rephase a modulator, reset a keyed entropy address, or change periodic codec keyframe scheduling. Presentation FPS remains outside score rendering semantics.

The first source cue is at0; later source cue frames strictly increase. Each cue contains:

- `source_indices`: a nonempty ordered list of source-bank indices; repeated indices are allowed and meaningful;
- `frames_per_source`: the integer number of semantic frames for each sampled entry;
- `mode`: `hold`, `loop`, or `ping-pong`;
- `reset_history`: an explicit decision to clear all history at the cue's first frame.

For the active cue starting atC, the source step is `floor((N-C)/frames_per_source)`. `hold` advances through the list then clamps to its last entry. `loop` wraps modulo the list length. `ping-pong` traverses `0,1,...,L-1,L-2,...,1,0,...`, without duplicating either turning endpoint; a singleton remains on that entry. A new cue restarts this source cursor at0. It does not restart global operator time.

This creates authored cuts without a new graph language. A cut with `reset_history=false` permits the previous scene's corrupted output to haunt the new source. A cut with `true` begins the new scene with empty histories. Both decisions are explicit in the score identity.

## History transitions

History belongs to each stable operator instance and never crosses into another instance implicitly. Its interpretation remains the ordinary operator's contract: for example channel-time retains input frames, while motion-lattice and synthetic codec prediction retain output frames.

At each semantic frame, operations occur in this order:

1. Evaluate the active compatible genome and source cue.
2. Apply source-cut and explicit reset cues before any operator runs. An all-history reset takes precedence over targeted resets at the same frame.
3. Run the ordered ordinary operator stack against the selected normalized source.
4. Validate every output and retained state before accepting it.
5. If this frame is in the delivery interval, compute its receipt and deliver the immutable frame view.

An explicit reset cue with an empty `operators` array resets every instance. Otherwise it names the exact existing instance IDs to clear. Targets are treated as a set for canonical serialization; duplicate targets are rejected. Resetting one instance does not clear any downstream instance unless it too is named.

Parameter changes do not automatically reset history. Before an enabled temporal operator runs, its retained history is trimmed to the current declared capacity, keeping the newest frames. Increasing capacity later cannot recover discarded frames: new history fills on subsequent semantic ticks, and the operator's documented missing-past policy applies. A newly enabled operator starts with empty state because every bypassed frame explicitly clears that instance. History age therefore never silently becomes a count of intermittent enabled executions.

If a history depth reaches zero, all retained state for that instance is cleared. Changing a raster from weave to progressive and back follows this rule. Input/output dimensions cannot change, because the validated source bank has one fixed canvas and operators must preserve it.

There are no unrestricted cycles, cross-instance feedback references, hidden checkpoint files, process-global histories or wall-clock inputs.

## Strict JSON and canonical identities

Serialized score JSON has the following exact top-level key order:

`format`, `schema_version`, `policy_version`, `engine_contract_version`, `frame_count`, `sources`, `keyframes`, `locks`, `source_cues`, `reset_cues`.

`format` is exactly `faultmine-score`. Every field is required. Unknown fields, duplicate keys, unsupported versions, fractional integer fields, overflow, invalid UTF-8 and malformed nesting are rejected. This applies to nested schema-owned objects as well as the top level. Existing strict genome parsing handles each embedded ordinary genome.

Keyframe objects contain `frame`, `transition`, `genome_identity`, `genome`, in that order. The embedded genome is an object. Its recorded identity must equal the ordinary canonical genome hash including the genome serializer's final LF. Within the enclosing score, that embedded object's trailing LF is removed; the complete compact score ends in exactly one LF. Source/cue array order is semantic; operator-lock, parameter-lock and targeted-reset sets serialize in sorted canonical order.

Score identity is SHA-256 of the ASCII domain `FAULTMINE-SCORE-v1`, one LF, then the complete canonical score bytes including their final LF. This binds the full source bank, every genome, all semantic frame positions and all history policies.

Each rendered `ScoreFrameReceipt` contains `format="faultmine-score-frame"`, `policy_version`, `score_identity`, `frame_index`, `source_index`, `source_cue_frame`, `source_identity`, `genome_identity`, `output_identity`, and `frame_identity`. Output identity is the existing normalized RGBA8 image identity.

Frame identity hashes the ASCII domain `FAULTMINE-SCORE-FRAME-v1`, one LF, and the compact receipt object **without** its `frame_identity` field, followed by one LF. Keys use the order listed above. The final serialized receipt appends the calculated `frame_identity` field and one LF. This binds exact pixels to the entire authored history, selected normalized source, evaluated ordinary genome, global frame and source-cue origin.

An unchanged output can have a different score frame identity if the authored score differs. This is deliberate provenance, not a pixel-deduplication rule. Pixel equality remains available through output identity.

## Replay APIs and cancellation

`evaluate_score_frame(score, registry, N)` validates the score and exposes the exact ordinary genome, source index, active source-cue frame, and reset instruction atN. It does not render or manufacture a history state.

`render_score_at_frame(score, sources, registry, N)` deterministically replays from0 throughN with private state and returns an image, score receipt, or contextual error. Prior calls and request order do not affect it.

`render_score_sequence(score, sources, registry, begin, end, callback)` replays once from0 through `end-1` and delivers `[begin,end)` in increasing global-frame order. Warmup uses every preceding evaluated genome/source/cue. Callback image and receipt references are borrowed until the callback returns. No array of output frames is retained by the engine.

Returning false stops immediately after that delivered frame. `delivered_frames` includes it and `cancelled=true`; cancellation is not an execution error. A render error reports the delivered count truthfully and includes global frame/operator context where applicable. Exceptions thrown by a caller's callback remain the caller's responsibility.

All structural score validation, source-bank checks, and request work/history estimates finish before the first operator executes or callback runs. Executor-specific parameter errors not expressible through generic schema or history estimators may arise during replay; no failed frame receives a receipt.

## Resource ceilings

| Resource | Limit and accounting |
| --- | --- |
| Duration and replay prefix | 4096 semantic frames, including warmup |
| Genome keyframes | 64, each obeying the existing64-operator contract |
| Total keyframe parameter values | 65536 |
| Score input/canonical JSON | 8MiB |
| Source bank | 64 unique normalized images,256MiB total |
| Source cues / reset cues | 256 of each |
| Entries per source cue | 64 |
| Frames per sampled source | 1..4096 |
| Per-operator retained state | At most8 frames and64MiB |
| Aggregate retained histories | Sum of each instance's maximum requested history over the replay prefix ≤256MiB |
| Pixel/operator work | Sum over replay ticks of `pixels * max(1,enabled_operator_count)` ≤512Mi |
| Genome evaluation work | Largest serialized keyframe genome byte count × requested replay-prefix length ≤128MiB |

The aggregate estimate intentionally sums per-instance peaks even when their peaks occur at different frames. This conservative rule keeps the bound inspectable. Legacy temporal executors without a history estimator reserve one full image per enabled instance; score policy applies the64MiB per-instance ceiling to them too. These tighter limits belong to the additive score API and do not change legacy random-access acceptance.

History estimates must be whole-frame allocations. The actual executor state is checked against its declared allocation and the canonical canvas. The ceilings describe source/history/work products; temporary operator buffers, hash input buffers and allocator overhead are additional bounded implementation costs, not a process-RSS promise.

## Verification responsibilities

`tests/score_tests.cpp` exercises independent source-sampling tables, known evolving-feedback arithmetic, retained-memory distinction from isolated morph renders, targeted/all resets, global phase continuity, shrinking/growing depth, bypass/re-enable age, ordinary pipeline compatibility, full-range integer interpolation, discrete switching, lock rejection, JSON roundtrip/negative cases, source/genome tampering, streamed versus shuffled random replay, cancellation, and preflight resource rejection before callbacks or executor invocation.

Qualification receipts must name the tested commit/toolchain. Native Windows builds, portable package decoding and owner visual evaluation remain separate gates. A future incremental cursor may accelerate this replay definition only with byte-and-receipt equality tests; it may not introduce a second canonical interpretation of score history.
