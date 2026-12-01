# Deterministic trajectories as authored scores

Status: additive FAULT-RENAISSANCE-001 research, Draft/HOLD. This adapter connects existing exploration policy 1 trajectories to authored score policy 1. It changes no v1 mutation, lineage, genome, project, pipeline or R1 foundry semantics. CPU output and explicit semantic frame indexing remain authoritative.

## Ordinary scores with separate derivation

`score_trajectory.hpp/.cpp` provides two factories:

- `make_excavation_score_trajectory(anchor, registry, request, expanding, layout, scene)`;
- `make_morph_score_trajectory(first, second, registry, locks, layout, scene)`.

Both return an ordinary `Score` and a `ScoreTrajectoryDerivation`. The `.fmscore` remains a complete render definition using the existing score schema. Its sibling trajectory sidecar preserves how the key genomes were derived, including exact ordered parent genomes. The sidecar binds the complete score identity, so source selection, duration, reset cues, key positions, transitions and locks are also protected against accidental mismatching. This research provenance must not be relabeled as an ordinary FM-009 mutation or FM-010 lineage node.

The adapter does not render, load images, choose an output path, or rank artistic quality. A caller supplies normalized source declarations and cues in `ScoreTrajectoryScene`; the ordinary renderer or `validate_score_sources` verifies every actual normalized image against those declarations before CPU replay. Original source/transform recipes belong in the normal review bundle alongside these identities.

## Frame placement and interpolation

`ScoreTrajectoryLayout` requires 2..64 explicit `keyframe_frames`, strictly increasing from frame 0 within an explicit duration of 2..4096 frames. The adapter never guesses placement or silently extends duration. A caller may generate evenly spaced placements with:

`frame[k] = floor(k * (frame_count - 1) / (key_count - 1))`

The caller must require `frame_count >= key_count` so placements remain distinct. Irregular lists are equally valid. The final key may precede the final frame; the remaining tail holds that key. Every interval uses the requested incoming `morph` or `hold` policy, and the final key always holds. Sidecar validation rejects mixed interval policies because this factory contract describes one explicit incoming policy.

For a morph trajectory with K keys, the ordinary key genome at index k is existing `morph_trajectory` fraction `k/(K-1)`. It is then placed at `keyframe_frames[k]`. Between those keys, the ordinary score policy performs local rational interpolation between the already-derived key genomes. Irregular placement and integer rounding can differ from one direct global morph over the duration; the key list and frame placement make that distinction explicit. Discrete parameters and enabled flags keep the existing halfway-switch policy. Primary locks and root seed retain their existing precedence.

Both supplied morph parents are retained exactly, including a different secondary root seed or secondary values overridden by primary locks. Frame 0 equals the first parent exactly. Every morph key, including the real zero-fraction anchor, retains its ordinary `ExplorationRecord`. The final derived genome can differ from the complete second parent where primary seed or locks require it; provenance records the actual result.

## Excavation addresses and neutral paths

An excavation score with K keys contains the unmodified anchor at frame 0, followed by K-1 results from existing `excavation_trajectory`. Only this explicit anchor has a null derivation record. Descendant k, beginning at 0, uses `request.ordinal+k`; every descendant excavates the original retained anchor independently. It is never an implicit walk through the previous descendant.

The request preserves seed, first ordinal, radius, gene family, numeric direction and exact lock set. Fixed-radius mode retains the requested radius for every descendant. Expanding mode uses existing policy:

`radius[k] = min(2, floor(3*k/(K-1)))`

Here 0/1/2 are low/medium/high and k indexes only descendants. The frame 0 anchor consumes no ordinal or radius slot. Overflow of the last unsigned 64-bit ordinal fails. The maximum ordinal remains legal with exactly one descendant. Even expanding mode rejects an invalid nominal radius instead of silently normalizing an invalid request.

Unrelated families, protected genes and the primary scaffold remain governed by existing excavation policy. A fully locked or absent requested family can produce a neutral path. Duplicate genomes and their independent derivation records remain explicit; the adapter neither invents variation nor removes scheduled keys. Direction is numerical parameter direction, not a promise of visual change.

## Source cuts and carried history

`ScoreTrajectoryScene` copies source declarations, source cues and reset cues exactly. The ordinary score validator checks identities, common dimensions, bank/cue bounds, source indices and reset targets. Key capture alone does not reset history. Operator histories carry through compatible changing genomes using score policy 1; explicit source cuts and targeted/all reset cues still apply at their declared global frames. Bypassed operators keep the score policy of clearing their private history.

A campaign typically evaluates each genome independently at its own declared source/frame address. An authored score carries the actual earlier outputs along the changing genome path. Those are different canonical results with different provenance. The score frame receipt remains bound to score identity plus global frame and actual output; a plain genome/frame identity is insufficient to describe its history.

A test uses feedback weight 0→256 over frames 0..4 with grayscale sources 0,40,80,120,160. The authored score produces 0,30,55,71,71. Independently replaying its final weight-256 genome on the final source produces 160. A targeted feedback reset at frame 3 instead makes authored frame 4 equal 120. Reference replay, streamed replay and cursor seeks agree exactly for each declared score.

## Strict sidecar schema and identity

The sidecar is strict JSON with format `faultmine-score-trajectory`, schema 1 and policy 1. Required top-level fields, in canonical order:

| Field | Meaning |
| --- | --- |
| `format`, `schema_version`, `policy_version` | Exact versioned adapter contract |
| `score_identity` | Complete ordinary score identity |
| `operation` | `excavation` or `morph` |
| `excavation` | Exact excavation recipe object, or JSON null for morph |
| `ordered_parents` | One excavation parent or two ordered morph parents; each has verified `genome_identity` and full ordinary `genome` |
| `keys` | One `{frame,derivation}` entry per ordinary score key |

The excavation recipe contains `seed`, `first_ordinal`, `radius`, `family`, `direction`, `expanding` and `locks`. A non-null derivation is the unchanged strict exploration policy 1 record. Locks use canonical sorted order; duplicate targets are rejected. Embedded genomes and exploration records omit their final LF only while embedded; their ordinary identities still include their ordinary final LF.

Canonical output is compact JSON in fixed field order with one final LF. Its identity is:

`SHA256("FAULTMINE-SCORE-TRAJECTORY-v1\n" + canonical_sidecar_bytes)`

The identity is not itself embedded, avoiding self-reference. Serialization APIs follow the same validated-value precondition as ordinary serialization. `parse_score_trajectory(text, score, registry)` accepts the exact required shape, checks every embedded parent identity, then performs full semantic validation. Unknown, duplicate or missing fields, wrong types, invalid UTF-8, unsupported versions, overflowing integers, changed parent order, wrong placement/locks, missing records and tampered score/key identities fail visibly.

Validation regenerates the complete recipe through the existing trajectory API, compares every canonical record and ordinary key genome, and separately calls `replay_exploration` for each retained record. Recomputing the sidecar's score binding after modifying a key cannot conceal an incorrect derivation. These content identities establish reproducibility/integrity, not an authenticity signature.

## Resource bounds

Ordinary score bounds remain: 64 keys, 4096 frames, same-size sources, 256 MiB declared source bank, 65536 total key parameter values, and 8 MiB canonical score JSON. The sidecar has its own 8 MiB input/canonical bound, one or two parents and exactly one entry per key. Existing exploration records remain bounded at 1 MiB each.

Before copying an anchor K times or generating points, the adapter checks cue/source/lock counts and a conservative key expansion budget. Each supplied parent's canonical genome byte length multiplied by K must fit 8 MiB, and its parameter count multiplied by K must fit 65536. This can reject a path whose specific locked/discrete values would ultimately use fewer bytes; it avoids generating a large population before discovering the aggregate limit. Completed score and sidecar sizes are checked again. No pixel bank is copied by this adapter.

Rendering/cursor preparation keeps the score's independent CPU work, history, source-bank and cached-plan budgets. A valid trajectory does not promise that every operator parameter combination can execute or that a full-resolution 4096-frame render fits those separate budgets. The contextual renderer reports failures without substituting proxy output.

## Qualification

`score_trajectory_tests.cpp` covers exact anchors, independent descendant addresses, expanding/fixed radius, directional families, neutral locked paths, ordered compatible morph parents, irregular timing, local rational/discrete transitions, held tails, source/reset preservation, carried-history scalar answers, reference/stream/cursor parity, arbitrary seek order, strict replay/tamper rejection, maximum keys/frame/ordinal boundaries, and preallocation byte limits. It compiles under GCC 14.2 with conversion/shadow warnings promoted to errors. Native Windows qualification is a separate integrated gate; owner visual acceptance remains pending.

An independent Python standard-library construction verifies exact canonical bytes for an empty-stack morph from root seed 0 to secondary root seed 1, a 1×1 opaque grayscale-10 source, duration 3, keys 0 and 2, incoming morph, default held source cue and no locks/resets:

- score identity: `e2ab31b7f2772b493d7e12c81dbd0d5634a03af3d227c040fd2696dbbce006c8`;
- trajectory identity: `3d04a59ec91640231be582d0a07b0ef173fec262a63e6f31bbd39d9f36c29485`;
- ordinary score 844 bytes; trajectory sidecar 1585 bytes, each including its final LF.

The exact secondary genome remains retained even though primary seed policy makes both derived empty-stack keys equal the first parent. No aesthetic admission or native playback performance claim follows from this technical qualification.
