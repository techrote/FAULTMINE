# Explicit phenotype campaigns

The second Renaissance exploration layer lives in `exploration_campaign.hpp/.cpp`. It adds inspectable illumination archives, constrained phenotype queries and deterministic adaptive campaigns. Existing Renaissance descriptors, single-parent excavation, morphs, legacy mutation policies, canonical pixels and R1 foundry HTML retain their previous meanings and outputs.

Campaigns search for coverage or for a user-declared relationship to a reference. There is no aesthetic fitness, learned model, automatic artwork admission or hidden quality score.

## Illumination archive

`IlluminationGrid` declares two different named phenotype axes, 2–32 bins on each axis, and independent inclusive axis bounds inside `0..65535`. Bounds are explicit, not fitted to the current population. This makes a cell mean the same thing after resume, new evaluations or a different worker schedule. A population can contain at most 4096 specimens.

For a value inside `[minimum, maximum]`, the cell coordinate is:

`floor((value - minimum) * bins / (maximum - minimum + 1))`.

A missing temporal axis or out-of-range value is retained in `unmapped_ordinals`; it is never clamped into an edge cell or invented as zero. Invalid descriptor versions, identities, duplicate ordinals, invalid axes and excessive grids fail before archive construction.

Specimens are considered in ascending explicit ordinal. Exact current-image pixel identities deduplicate to the earliest specimen. Every distinct mapped image remains in its cell's `member_ordinals`, while `duplicate_pixel_ordinals` separately records duplicate observations. `unique_pixel_count` counts distinct input pixels, including unmapped specimens. An illumination archive is an exploration summary; all campaign receipts and genomes remain inspectable, including duplicates and constraint rejections. Two temporal specimens with identical current pixels can have different temporal descriptors; exact-current-pixel deduplication is intentional and does not erase those full receipts.

The representative of each cell minimizes a transparent geometric distance to the integer cell centre. For each axis, the centre is:

`min(maximum, minimum + floor((2*bin + 1) * span / (2*bins)))`, where `span = maximum-minimum+1`.

Axis distance is `floor(abs(value-centre)*65535/span)`. Sum the two axis distances; use earliest ordinal for ties. This is a coverage representative, not an artistic winner. All cells are returned in row-major order. Population order and evaluation completion order do not change archive membership or representatives.

## Search intent and neighbourhood queries

`PhenotypeSearchIntent` exposes three modes:

- **coverage:** retain admissible specimens in explicit archive cells;
- **neighbour:** prefer a smaller declared descriptor distance to a retained reference;
- **directional:** prefer a larger signed change along one named phenotype axis, using descriptor distance to break equal-progress ties.

The reference is the complete 48-component descriptor, with its explicit temporal-reference availability. Eight caller-supplied weights expose the same eight component groups as Renaissance descriptor v1. Each weight is `0..1024`, with at least one nonzero weight. A maximum weighted distance may constrain the neighbourhood. At most seven unique named-axis intervals can additionally preserve measured properties, such as colour separation while searching for more edge energy.

`assess_phenotype` returns admission, all eight unweighted distance components and their weighted total, directional progress where applicable, the names of failed interval constraints, a neighbourhood failure flag and a directional-progress failure flag. A missing constrained axis rejects that specimen; a missing directional reference makes the intent invalid. Descriptor distance retains R1's missing-reference rule outside campaigns; campaigns require target and anchor to agree on temporal-reference availability.

For a directional search, progress is `(candidate_axis-reference_axis)*direction`, with direction exactly `-1` or `+1`. Minimum progress is `0..65535`. This measures a phenotype relationship and makes no promise about visual merit. It is deliberately separate from `numeric_direction`, which increases or decreases mutable numeric genome parameters through the existing excavation policy.

Queries sort neighbour results by ascending weighted distance; directional results by descending progress then ascending distance; coverage results by ordinal. Explicit ordinal breaks every remaining tie. Query results include input indices, ordinals and full assessments. They do not discard duplicate images, allowing a user to inspect distinct genetic routes to the same output.

## Campaign context and resource bounds

`ExplorationCampaignRequest` records normalized source identity, exact semantic output frame, optional exact reference frame, search seed, first candidate ordinal, candidate budget, epoch size, family, numeric gene direction, locks, initial/adaptive radius policy, anchor refresh interval, illumination grid and search intent. `CampaignAnchor` retains the complete ordinary genome, canonical current/reference pixel identities and descriptor. An absent intent reference is filled explicitly from the anchor at campaign start.

The policy bounds are:

| Resource | Bound |
| --- | --- |
| Candidate budget | 1–1024 |
| Fixed epoch size / one receipt submission | 1–64 |
| Archive cells | 2–32 bins per axis, at most 1024 cells |
| Current/reference semantic frame | 0–4095 |
| Retained anchor canonical genome | At most 1 MiB |
| All retained canonical genome text | At most 16 MiB |
| Checkpoint input | At most 8 MiB |
| Whole-operator locks | At most 64 |
| Parameter locks | At most 256 |
| Axis preservation constraints | At most seven unique axes |

The serialized-genome limit controls retained search data; it is not a claim that process RSS equals that text size. Typed containers, the registry and transactional state copies have additional bounded overhead. The caller separately budgets source images, render histories, worker count and output files.

The unsigned maximum ordinal is reserved as the archive's anchor reference. Candidate addresses must end below it; overflow and collision are rejected. `CampaignCandidate::parent_ordinal == nullopt` means the anchor. Every other parent is an actual candidate from an earlier completed epoch, never a same-epoch neighbour. Public UI manifests should encode ordinals as decimal strings to avoid JavaScript's 53-bit integer limit.

## Deterministic fixed epochs

The core owns search state, not render workers or files. The integration flow is:

```cpp
auto begun = start_exploration_campaign(request, anchor, registry.schema_registry());
// Check begun.ok(), then retain the returned campaign.
while (!campaign.progress().complete) {
    const auto pending = campaign.pending_ordinals();
    // Render campaign.candidate(ordinal)->derivation.genome at request.frame_index.
    // Render request.reference_frame when present; describe both explicit images.
    // Workers may finish in any order.
    const auto error = campaign.submit(evaluations);
    // On success, atomically persist campaign.serialize_checkpoint().
}
```

A task's mutation seed and ordinal are explicit. The existing `excavate_genome` produces its ordinary canonical genome and exact `ExplorationRecord`. The campaign never fabricates FM-009 lineage, changes the mutation seed according to worker order, or changes topology outside the accepted excavation scaffold.

An epoch's plan depends only on completed earlier epochs. Receipts from its tasks may arrive singly, in batches or in any order. Sparse completed receipts survive checkpoint roundtrip; `pending_ordinals()` returns only the missing work. Archive updates, radius adaptation and the next plan occur only after every task in the epoch has a valid receipt. The final epoch may contain fewer tasks than the configured size.

A submission is transactional. Invalid identity/descriptor/reference data, unknown or future ordinals, genome mismatches, conflicting receipts, resource limits or a failed next plan leave the prior campaign unchanged. Identical existing receipts are idempotent. The current implementation uses a bounded state copy for this strong guarantee; the caller should normally submit an epoch or a small group of completed workers rather than thousands of repeated no-op receipts.

## Parent selection and local adaptation

Every `anchor_refresh_interval`-th task, counted from the campaign's zero-based offset, starts from the exact retained anchor. The default is eight; zero disables these scheduled restarts. If no admissible parent exists, the anchor remains an explicit fallback. This keeps the search locally connected even when constraints reject all children.

Coverage searches rank occupied cells by the count of empty in-bounds four-connected neighbours, descending. Equal frontier counts prefer a representative used fewer times as a parent; remaining ties use ordinal. Tasks cycle through this ranked parent list using their campaign offset. Out-of-grid space is not counted as unexplored territory.

Neighbour and directional searches rank all admissible previous observations by their transparent intent, keep the first eight distinct current-image identities and cycle through them. The archive remains available for coverage inspection; targeted searches can use an admissible parent outside the displayed grid bounds. Hard phenotype constraints still govern admission.

Every candidate records its parent reason: anchor refresh, anchor fallback, coverage frontier, phenotype neighbour or phenotype direction. Every completed epoch records radius, next radius, occupied cells before/after, admitted/rejected counts, new distinct pixels, the relevant distance/progress extrema and whether the declared intent advanced.

Adaptive radius is categorical:

- coverage advances when the number of occupied cells grows;
- neighbour search advances when the best admissible non-anchor-image distance strictly decreases, or the first such specimen appears;
- directional search advances when the best admissible non-anchor-image progress strictly increases, or the first such specimen appears.

On advancement, lower the radius one band, stopping at low. On a stall, raise it one band, stopping at high. Fixed-radius requests disable this adaptation. Exact duplicates and no-op descendants do not fabricate progress. Locked genes and excluded families continue to obey the existing excavation policy at every radius and along every parent chain.

The epoch record exposes these measurements directly. A radius change is a reproducible exploration decision, never an inference that one image is artistically better.

## Checkpoint identity and replay

A checkpoint is strict versioned JSON with an outer `checkpoint_identity` and `payload`. The payload contains checkpoint version, campaign identity, normalized request, complete anchor and sorted evaluation receipts. Each receipt retains ordinal, expected child genome identity, current/reference pixel identities and all 48 descriptor values. No independently mutable copy of the archive, parent selection or adaptive radius is trusted on resume.

Campaign identity is SHA-256 of `FAULTMINE-EXPLORATION-CAMPAIGN-v1\n` followed by the fixed canonical serialization of `{request,anchor}`. Checkpoint identity is SHA-256 of `FAULTMINE-EXPLORATION-CHECKPOINT-v1\n` followed by the canonical payload. These strings use an actual newline byte after the version domain. Serialization fixes field order, integer formatting, lock normalization, constraint ordering and ascending receipt ordinals.

`resume_exploration_campaign` validates the strict schema and bounds, reconstructs the initial campaign, checks its immutable identity, then feeds retained observations through the same fixed-epoch planner. Every child genome and every parent/radius decision is regenerated. Receipt genome identities must match the regenerated tasks. A sparse current epoch is legal; a later epoch cannot appear before its predecessor is complete. Duplicate or out-of-order receipt ordinals are rejected. Unsupported versions, unknown/missing fields, duplicate keys, invalid numeric/enum data and a changed receipt digest fail clearly.

The checkpoint hash detects accidental alteration; it is not authentication. A descriptor and pixel identity in a receipt remain recorded observations until the caller freshly renders the retained normalized source at the specified frames and compares them. CLI `--verify` should perform that independent pixel/descriptor replay, compare files read-only and report the published engine build. Never describe JSON consistency alone as canonical image verification.

Projects exported for candidates should remain ordinary imported-genome roots, accompanied by their real exploration sidecars, retained ordered parents and campaign checkpoint. No legacy derivation kind is invented to fit the new policy.

## Navigator manifest contract

The new offline surface is separate from `foundry_html.hpp`; R1 review output stays byte-identical. `faultmine::explore::navigator_html(manifest_json)` consumes a presentation manifest with:

- `navigator_version`, `campaign_identity`, `source_identity`, `intent`, `grid`, `epochs`, `items`, and relative `checkpoint` path;
- each item has decimal-string `ordinal` (`null` for anchor), `stem`, `title`, canonical genome/pixel identities, semantic frame/reference, descriptor, nullable named-axis coordinates, parent ordinal/reason, epoch/radius, admission, distance components/total, directional progress, failed constraints, optional cell and representative flag;
- grid field names match `IlluminationGrid`; epoch field names match the public record.

The navigator is a presentation product. Local favourites, comparison pins, filters, map axes and visual sorting never alter a genome, checkpoint or canonical identity. Human review remains the artwork admission gate.

## Qualification

`renaissance_campaign_tests.cpp` checks analytic bins/centres, retained cell members, stable exact-pixel deduplication, missing/outside axes, resource negatives, transparent distance components, interval constraints and directional progress. Canonical CPU renders verify serial/three-worker/reversed-arrival equality, sparse interrupted resume, complete checkpoint replay, independent child derivation replay, transactional conflicting/unknown receipt rejection, strict schema/digest negatives, frozen locks, family isolation and deterministic radius expansion on stalls.

The standalone strict GCC C++20 build uses `-Wall -Wextra -Wconversion -Wsign-conversion -Wpedantic -Werror`. Native CI and owner visual acceptance remain separate qualification gates.
