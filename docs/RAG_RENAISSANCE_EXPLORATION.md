# FAULTMINE Renaissance exploration contracts

Status: FAULT-RENAISSANCE-001 research candidate, Draft/HOLD for owner visual evaluation. All functions are CPU/model operations, with no GPU, clock, filesystem, external service or machine-learning dependency.

## Compatibility and authority

`exploration.hpp/.cpp` is additive. It does not replace FM-014 visual descriptor v1, FM-009 mutation policy v1, FM-010 crossover policy v1, project schema v2, canonical genome serialization or any pixel renderer. Existing persisted descriptors and lineage retain their meanings.

New operations produce ordinary canonical genomes and a separate versioned `ExplorationRecord`. A project may load the resulting genome as an explicit imported root, while the companion research record preserves its full actual derivation. It must never be mislabeled as an ordinary FM-009 mutation or FM-010 crossover. The complete ordered parent genomes must be retained alongside their identities so `replay_exploration` can regenerate and verify the child.

The descriptor, map and novelty selection describe measurable differences. They neither rank artistic merit nor admit artwork. Pixel rendering remains the authoritative CPU pipeline. A generated genome still requires successful canonical rendering before a user-facing tool adopts it.

## Phenotype descriptor v1

This is **Renaissance phenotype descriptor version 1**, a distinct type from FM-014 `VisualDescriptor` version 1. It has exactly 48 unsigned components in `0..65535` and an explicit `has_temporal_reference` flag. The input is validated canonical RGBA8. RGB bytes are inspected without alpha compositing; alpha intentionally does not affect the descriptor.

Integer luminance is the accepted expression `(54*R + 183*G + 19*B + 128) >> 8`. Every normalized sum uses `(sum*65535 + denominator/2)/denominator`; an empty sampling set is zero. The global 512 MiB image bound makes all accumulators/products fit unsigned 64-bit arithmetic.

| Components | Meaning | Exact rule |
| --- | --- | --- |
| 0–7 | Eight luminance histogram occupancies | Bin `Y/32`, normalized by pixel count |
| 8–19 | Four-bin R, G and B histograms | Bin `channel/64`, four consecutive bins per channel |
| 20–35 | Spatial luminance layout | 4×4 grid: `cell_x=floor(x*4/width)`, analogous Y; mean Y scaled by 255; empty cells zero |
| 36–37 | Horizontal and vertical edge magnitude | Mean absolute adjacent luminance difference / 255 |
| 38–40 | Channel separation | Mean absolute R–G, G–B, B–R difference / 255 |
| 41–42 | Horizontal and vertical asymmetry | Mean absolute luminance difference to the reflected coordinate / 255 |
| 43 | Eight-pixel block seams | Adjacent luminance differences across positive X/Y multiples of eight / 255 |
| 44 | Fine spatial oscillation | Mean absolute second difference `abs(2*center-left-right)` in both axes / 510 |
| 45 | Luminance dispersion | `65535 - min(65535, round(sum(hist8[i]^2)/65535))` using normalized bins |
| 46 | Temporal mean RGB change | Mean absolute RGB byte difference to explicit reference / 255 |
| 47 | Temporal changed-pixel occupancy | Fraction of pixels where any RGB channel differs from explicit reference |

Dispersion is a deterministic histogram diversity proxy, **not Shannon entropy**. Channel separation is a transparent absolute-difference measurement, **not statistical correlation**. No claim of perceptual equivalence is made.

Temporal reference is an optional explicit image pointer whose dimensions/format must match. A still descriptor has `has_temporal_reference=false` and components 46/47 exactly zero. Callers choose and record which semantic frame supplied the reference; there is no implicit frame history. A stationary temporal sample remains distinguishable from an unknown temporal reference by the flag.

## Transparent distance and map

Distance exposes eight separately named component groups: luminance histogram, colour histograms, spatial layout, edges, channel separation, symmetry, texture (seams/second-difference/dispersion), temporal change. Each component is the rounded mean absolute difference across that group's dimensions. The aggregate is the sum of component values times eight caller-supplied integer weights in `0..1024`, default one. Invalid descriptor versions/components and excessive weights fail.

If either specimen lacks an explicit temporal reference, temporal distance is omitted rather than inventing motion. This permits mixed still/temporal exploratory populations, but is not a claim of a mathematical metric across missing-data cases. A fully temporal search should give every specimen a reference.

`project_phenotype` maps to two explicit axes, each `0..65535`. It is a feature map, not a learned embedding or canonical phenotype identity. Supported axes:

- **brightness:** occupancy-weighted luminance histogram bin centers (an approximation, not exact mean luminance);
- **edge energy:** mean horizontal/vertical edge components;
- **colour separation:** mean of three channel-separation components;
- **spatial variation:** range of the sixteen layout means, including zero-valued empty cells for tiny images;
- **asymmetry:** mean horizontal/vertical asymmetry;
- **block seams:** component 43 directly;
- **temporal change:** mean of components 46/47; unavailable without an explicit reference.

Coordinates never depend on the population's ordering, size, selected items or completion order. Users can inspect named axes and choose another pair without changing any genome or output pixel.

## Novelty and archive coverage

`select_phenotype_novelty` accepts at most 4096 explicitly addressed specimens, 4096 archive descriptors and 4096 requested selections. The request must additionally stay at or below 8 Mi descriptor-distance evaluations, conservatively estimated as `population*(archive+min(selection,population))`. Oversized requests fail before the search rather than truncating silently.

Specimens require valid lower-case SHA-256 genome/pixel identities and unique ordinals. Processing order is ascending ordinal, then genome identity and pixel identity. Exact-pixel duplicates collapse to the earliest representative for coverage selection; their original genomes/provenance remain the caller's retained records.

Without an archive, the first choice is the earliest representative. With an archive, the first choice maximizes its minimum distance to the archive. Subsequent choices maximize minimum distance to the archive plus selected specimens; ties use the same fixed order. `entry_distances` report that actual minimum at admission, with zero for an unreferenced initial choice. The algorithm updates nearest distances incrementally and never invokes randomness.

An archive is a collection of previously examined descriptors, not an artistic training set. Its purpose is to reveal different regions. Selected outputs still require human judgement.

## Gene families and local excavation

`GeneFamily` is explicit: `all`, `structure`, `representation`, `colour`, `temporal`, `mask`. The classifier is public and test-covered. Colour/temporal prefixes and a fixed representation list define known families. Structural addressing/reconstruction is the default. `mask_*`, `region_*` and `threshold` parameters are spatial-mask genes; ordinary address masks such as `fault.address-xor.mask` stay structural. This makes “structure rather than colour” and “mutate only the mask” reproducible constraints.

An `ExcavationRequest` records seed, independent unsigned ordinal, low/medium/high radius, family, direction and primary locks. The operation:

1. validates the parent, request and locks;
2. adds parameter locks for every excluded family;
3. for directional requests, also locks all non-ranged-numeric genes;
4. invokes the existing FM-009 typed descendant generator at the explicit seed/ordinal/radius;
5. projects changed parameters back onto the parent's **exact original ordered scaffold**, matching stable instance/type/version;
6. discards all insertions/removals/reorders/substitutions, retains the primary root seed and enabled flags, and reapplies original locks;
7. when directional, reflects the candidate numeric displacement into the requested sign and clamps to the descriptor range;
8. validates the child and records the exact parent/child identities plus request.

High-radius FM-009 parameter movement is retained, but a parameter change lost because its operator was removed/substituted in the internal candidate is not resurrected under a fabricated identity. Such projection can produce an explicit no-op. No-op output includes `changed=false` and an explanation. This is why excavation has its own research policy record rather than pretending to be an unchanged FM-009 derivation.

Direction is `-1`, `0`, or `+1`. Positive/negative directions mean decreasing/increasing **numeric parameter values**, not a promised visual response. No hidden image-quality feedback loop is used.

## Compatible genome morphing

Compatibility requires identical operator counts and ordered stable instance IDs, type IDs, versions and typed parameter keys. Incompatible topology is rejected. This deliberately bounded first policy does not invent matches or switch graph topology.

For a fraction `numerator/denominator`, require `0 <= numerator <= denominator` and a nonzero 32-bit denominator. For ranged numeric genes:

`step = floor(abs(B-A)*numerator/denominator)`; move by `step` from A toward B.

The implementation uses unsigned order keys for signed values and divide-first multiplication. It handles the complete signed/unsigned 64-bit endpoint range without overflow, undefined signed shifts, floating point or platform-dependent rounding. Integer step rounding is toward A; interpolation does not claim fractional values below the genome's integer precision.

All other parameter domains, including bitmasks, text assets, choices and booleans, switch together from A to B when `2*numerator >= denominator`. Enabled flags use the same threshold. Primary whole-operator/parameter locks preserve A. Root seed always remains A's root seed; if parent seeds differ, the endpoint intentionally retains A's seed and is not claimed to equal B byte-for-byte. Engine/genome schemas and stable instance IDs remain unchanged.

## Family crossover

`crossover_gene_family` uses two ordered compatible parents. Parent one owns the exact scaffold and root seed. Matching parameter families are copied from parent two, respecting primary locks; unrelated families remain from parent one. Enabled flags are inherited only for whole matching operator families. `all` copies every unlocked gene. `mask` copies only explicit spatial mask parameters and does not inherit unrelated operator-enabled state.

This implements coherent structure/colour/temporal/mask inheritance without random interleaving. Parent order and family are recorded exactly. It does not replace FM-010's broader typed multi-parent crossover or invent secondary topology.

## Bounded trajectories and provenance replay

A morph trajectory has 2–256 points. Point `k` is exactly fraction `k/(count-1)`; each point is independently reproducible using its record. An excavation trajectory has 1–256 independently addressed points with ordinal `begin+k`; overflowing address ranges fail. Expanding trajectories move through low/medium/high radius by `min(2,floor(3*k/count))`. They all excavate the same retained parent; no hidden sequential chain changes provenance.

`ExplorationRecord` uses policy version 1 and a fixed strict JSON shape: operation, ordered parent identities, resulting genome identity, seed, ordinal, radius, family, direction, fraction and locks. All locks serialize in sorted, deduplicated order. Irrelevant fields use fixed defaults. The parser rejects duplicate/unknown/missing fields, unsupported versions/operations, noncanonical identities, invalid numerics/enums, duplicate lock targets, irrelevant operation state and more than 1 MiB input. Lock limits are 64 operator targets and 4096 parameter targets.

`replay_exploration` checks the supplied ordered parent identities, regenerates through the named operation, and requires the exact resulting genome identity. Different parent order, tampered result identity, missing parents or changed replay semantics fail visibly. Source and semantic frame identities belong in the caller's artwork/export record alongside the ordinary genome; these APIs do not secretly choose either.

## Qualification and disposition

`renaissance_exploration_tests.cpp` covers analytic descriptor vectors, explicit temporal references, malformed/resource-bound cases, map axes, archive-driven novelty, order invariance, exact-pixel dedupe, family isolation, signed directional search, topology/root/lock preservation, compatible morph endpoints/discrete switching, full-width integer interpolation, family inheritance, finite trajectories, strict record roundtrip and independent replay/tamper rejection.

This is a **PROMOTE technical candidate** for the research branch: transparent, bounded exploration surfaces with exact provenance. No aesthetic-quality predictor, learned projection, automatic artwork admission, region-preserving phenotype guarantee, arbitrary topology morph or optical-flow inference is claimed. Owner visual review remains the disposition gate.
