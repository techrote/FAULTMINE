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
| Parameters per anchor operator | At most 256 |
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

`resume_exploration_campaign` first scans unquoted JSON structure without building a tree: at most 64 nested containers, 1024 array entries, 512 object members and 262144 structural separators. This bounds generic-parser allocation and duplicate-key work; escaped punctuation inside parameter strings does not count as structure. It then validates the strict schema and bounds, reconstructs the initial campaign, checks its immutable identity, then feeds retained observations through the same fixed-epoch planner. Every child genome and every parent/radius decision is regenerated. Receipt genome identities must match the regenerated tasks. A sparse current epoch is legal; a later epoch cannot appear before its predecessor is complete. Duplicate or out-of-order receipt ordinals are rejected. Unsupported versions, unknown/missing fields, duplicate keys, invalid numeric/enum data and a changed receipt digest fail clearly.

The checkpoint hash detects accidental alteration; it is not authentication. A descriptor and pixel identity in a receipt remain recorded observations until the caller freshly renders the retained normalized source at the specified frames and compares them. CLI `--verify` should perform that independent pixel/descriptor replay, compare files read-only and report the published engine build. Never describe JSON consistency alone as canonical image verification.

Projects exported for candidates should remain ordinary imported-genome roots, accompanied by their real exploration sidecars, retained ordered parents and campaign checkpoint. No legacy derivation kind is invented to fit the new policy.

## Navigator manifest contract

The new offline surface is separate from `foundry_html.hpp`; R1 review output stays byte-identical. `faultmine::explore::navigator_html(manifest_json)` consumes a presentation manifest with:

- `navigator_version`, `campaign_identity`, `source_identity`, `intent`, `grid`, `epochs`, `items`, and relative `checkpoint` path;
- each item has decimal-string `ordinal` (`null` for anchor), `stem`, `title`, canonical genome/pixel identities, semantic frame/reference, descriptor, nullable named-axis coordinates, parent ordinal/reason, epoch/radius, admission, distance components/total, directional progress, failed constraints, optional cell and representative flag;
- grid field names match `IlluminationGrid`; epoch field names match the public record.

The implementation reads item ordinals, stems, titles, genome/pixel identities, frame/reference, descriptor, nullable axes, parent ordinal/reason, epoch/radius, admission, distance components/total, directional progress, failed constraints, optional cell and representative flag. It reads epoch fields `epoch`, `radius`, `next_radius`, `occupied_before`, `occupied_after`, `admissible`, `rejected`, `new_unique_pixels` and `intent_progress`; all radius values are names. `intent` can be the full request (with its nested `intent`) or the intent object itself. Large numeric addresses in the presentation object remain decimal strings.

The gallery offers explicit filters and two comparison pins. The inspector exposes complete identities, all descriptor components, search intent, downloadable ordinary genomes/projects/derivation records, parent paths and direct children. The archive has a focused viewport around occupied cells plus a full-grid toggle; this crops the view without changing bins, coordinates or coverage counts. Lineage groups actual candidates by epoch. Comparison provides both complete images, a keyboard-accessible wipe slider and the eight descriptor-distance groups with declared weights. Ordinals above `2^53` retain their complete decimal strings in selection, lineage links, filters and exported choices. Favourite exports retain exact source/campaign/genome/pixel references and do not declare artwork acceptance.

A visible policy summary states coverage, neighbour or directional intent, gene family, optional maximum distance and axis intervals, and lock counts. The normalized-source view reads the mandatory `source.bmp`, displays its exact identity beside the selected result, and offers a second keyboard-accessible input/output wipe. Selecting another specimen through its parent path updates that comparison. Source pixels and specimen pixels remain separate identified artifacts; this view does not compute a new canonical result or invent a source phenotype descriptor.

The navigator is a presentation product. Local favourites, comparison pins, filters, map axes and visual sorting never alter a genome, checkpoint or canonical identity. Human review remains the artwork admission gate.

## Qualification

`renaissance_campaign_tests.cpp` checks analytic bins/centres, retained cell members, stable exact-pixel deduplication, missing/outside axes, resource negatives, transparent distance components, interval constraints and directional progress. Canonical CPU renders verify serial/three-worker/reversed-arrival equality, sparse interrupted resume, complete checkpoint replay, independent child derivation replay, transactional conflicting/unknown receipt rejection, strict schema/digest negatives, frozen locks, family isolation and deterministic radius expansion on stalls.

The standalone strict GCC C++20 build uses `-Wall -Wextra -Wconversion -Wsign-conversion -Wpedantic -Werror`. Native CI and owner visual acceptance remain separate qualification gates.

## Executed navigator visual check

The first navigator qualification used 33 actual canonical CPU renders: the retained broken-decoder anchor and 32 campaign descendants at frame 2 with frame 1 as reference. Four fixed epochs populated four of 64 declared cells. Candidate addresses span JavaScript's `2^53` boundary. Chromium `file://` checks passed at 1440×1000 and 390×844, including all specimen links, exact large ordinals, A/B distance agreement, wipe control, archive viewport/full-grid toggling, member inspection, lineage, search, persistent favourites and provenance-preserving review export. Thirteen invalid relative/URL paths were rejected and script-closing label text remained inert. There were no JavaScript errors, external requests or horizontal layout overflow. Exact header/manifest identities are retained in `audits/fault-renaissance-001/campaign-navigator-browser.json`.

Manual inspection found the early low-radius descendants intentionally close to their anchor. Later epochs exposed stronger angular reconstruction and contour-like motion, especially candidate ordinals ending `41013` and `41015`. A dark coarse block specimen occupied a distinct cell but was less compelling visually; this is a concrete example of why archive coverage does not establish artistic quality. These are preliminary engineering observations, not owner artwork admission.

## Campaign resource and targeted-search qualification

Additional core tests execute exact-distance neighbourhoods, measured directional targets, wholly rejected directional campaigns, explicit anchor fallback, targeted checkpoint replay, escaped-string parser preflight and early oversized-container rejection. The new `fault.chroma-reconstruction` family is representation; existing classifications are unchanged.

A bounded Linux GCC Release probe rendered actual 128×96 relay-garden pixels through broken-decoder at semantic frame 2, referencing frame 1. The 128-candidate / 16-task-epoch campaign took 702 ms for rendering/search and 11 ms for checkpoint reconstruction; 128 candidates with one-task epochs took 923 ms and 50 ms respectively. The maximum 1024 candidates / 64-task epochs took 6451 ms for rendering/search, 6 ms for serialization and 220 ms for exact checkpoint reconstruction. That checkpoint was 627390 bytes and retained 1645821 canonical-genome text bytes. The complete three-case process peaked at 29248 KiB RSS. Every reconstructed checkpoint matched exactly. These are measured host results, not Windows performance guarantees; complete measurements and source/binary hashes are retained in `audits/fault-renaissance-001/campaign-benchmark.json`.

The authored score player was independently checked against the principal's actual 48-frame wavelet score. Every slider frame selected its exact CPU image and receipt; play/pause, source comparison, three key jumps, two source-cut jumps, one reset jump, twelve thumbnails and endpoint steps passed. Desktop/mobile layouts had no horizontal overflow, JavaScript errors or external requests. No player source change was necessary. Evidence is in `audits/fault-renaissance-001/score-browser-results.json`; physical owner acceptance remains pending.

Later qualification exercises two real 48-candidate structure campaigns with the same 256×192 source and seed. Coverage occupies seven cells; a neighbour request bounded at weighted distance 10000 admits 17 candidates and occupies one. Both complete navigators pass source inspection, A/B integer distance comparison, fixed archive/member inspection, lineage, filters and favourite exports on desktop and mobile. The authored player now also exposes current normalized-source downloads, validated generated-original previews/ledger links, and optional trajectory derivation downloads. Exact evidence is retained in `audits/fault-renaissance-001/research-navigation-browser.json`, with compact inspected captures and observations in `audits/fault-renaissance-001/search-intent-review.md`.
