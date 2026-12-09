# Temporal-corruption structural vocabulary

Status: `TEMPORAL-CORRUPTION-RENAISSANCE-002`, **Experimental / Draft / HOLD**.
These three CPU operators introduce new type IDs at type version 1. They do
not change any accepted v1 or Renaissance operator, default recipe, golden,
genome/project/source identity, named entropy contract or historical search
address. Their descriptors set `minimum_topology_mutation_policy=3`.

The implementation is `src/core/temporal_corruption_structural.cpp`; the
independent reference suite is `tests/temporal_corruption_structural_tests.cpp`.
Registration and the complete explicit default factory are declared in
`include/faultmine/temporal_corruption_structural.hpp`.

## Intent and composition

| Type | Modelled failure | Distinction from prior vocabulary |
| --- | --- | --- |
| `fault.address-fracture` | Content-conditioned disagreement at multiple page-address scales | Nested conditional many-to-one page aliases, with an explicit boundary at every level; neither one whole-tile shuffle nor one Morton interpretation |
| `fault.bitplane-coupling` | Bit significance controls spatial sampling distance and channel coupling | Each binary plane has its own directional neighbourhood; unlike a per-byte bit swap or one RGB offset |
| `fault.erasure-reconstruction` | Missing packet data is rebuilt from surviving packets under competing reconstruction rules | Survival topology controls directional donor choice; unlike a fixed wrong block predictor or a noise overlay |

These are stateless stage transforms. They do not secretly inspect a frame
clock or retain another operator's memory. A temporal operator before them
can change their input; a temporal operator after them can retain and evolve
their corrupted output. An authored score can vary explicit thresholds,
failure amounts and field phase while the ordinary stateful stages carry
their own history. Thus local changes can alter the next reconstruction
without introducing an unrestricted feedback graph.

Every value in a default is present in the ordinary genome. There is no preset
file, hidden seed, implicit time source, GPU authority or external decoder.

## Common mask and gate semantics

Every operator has `boundary=wrap|clamp|fill` and the existing four spatial-mask
parameters: `mask_mode`, `mask_threshold` (u64, 0..255), `mask_scale` (u64,
1..256), and `mask_invert` (bool). The modes and their formulas retain the exact
[spatial-mask-v1 contract](RAG_RENAISSANCE_STRUCTURAL.md). Noise uses the same
purpose `renaissance-spatial-mask-v1`, words `[x/scale,y/scale,scale]`, and
inclusive byte threshold. All predicates inspect immutable stage input.
Unselected destinations recover all four input channels after the complete
fault. The mask does not prevent a selected destination from reading an
unselected input region, nor constrain later operators in the stack.

Address fracture and erasure additionally expose a field gate:

| Parameter | Range / meaning |
| --- | --- |
| `gate` | `all`, `luma-high`, `luma-low`, `bitplane` |
| `threshold` | u64, 0..255 |
| `field_phase` | u64, 0..255; additive byte phase of the fixed address-key field |

Given a scalar luminance `Y`, `all` admits it, `luma-high` admits `Y>=threshold`,
`luma-low` admits `Y<=threshold`, and `bitplane` admits a nonzero bit at
`threshold mod 8`. Luminance is the accepted exact
`(54R+183G+19B+128)/256`. Address fracture samples each page's clipped center;
erasure uses the rounded mean over each actual, possibly partial, packet.

The field key's low byte is shifted by `field_phase` modulo 256, then compared
**strictly below** `fracture_256` or `loss_256`. An amount of zero admits no
faults; 256 passes the probability condition everywhere. The content gate
still applies. This probability threshold is distinct from the older mask's
inclusive threshold. Phase is ordinary genome data, not a hidden clock. Its
named entropy addresses never include traversal order or worker identity.

## Multiscale address fracture

| Parameter | Kind / range |
| --- | --- |
| `page_log2` | u64, 1..8 |
| `levels` | u64, 1..6 |
| `axes` | `x`, `y`, `xy`, `alternating` |
| `routing` | `swap`, `fold-low`, `fold-high`, `carry-positive`, `carry-negative` |
| `fracture_256` | u64, 0..256 |

For level `l=0..levels-1`, page side is `s=2^(page_log2+l)` and half-page is
`h=s/2`. Its grid uses ceil divisions of the real image extents. For page
`(px,py)`, sample the immutable input at
`(min(px*s+h,width-1), min(py*s+h,height-1))`. The page is active only when its
content gate and byte probability both pass. The key is the accepted named
stream seed for root seed, stable instance ID, purpose
`temporal-corruption-address-page-v1`, and words `[px,py,s]`.

Each destination starts at its own logical coordinate. Visit the levels from
coarsest to finest. Before each level, independently resolve both coordinates
against the **whole image** using the explicit boundary. An absent fill
coordinate ends the walk as an absent pixel; a later level cannot revive it.
For a present coordinate, choose its containing page from the precomputed
immutable field. An inactive page leaves the resolved coordinate unchanged.

An active page maps each selected axis coordinate `q` as follows:

| Routing | New logical coordinate |
| --- | --- |
| `swap` | `q XOR h` |
| `fold-low` | clear bit `h` in `q` |
| `fold-high` | set bit `h` in `q` |
| `carry-positive` | `q+h`, with no local-page wrap |
| `carry-negative` | `q-h`, with no local-page wrap |

`alternating` selects X on even level indices and Y on odd level indices;
these indices remain anchored to finest level zero. The other axes choices
select their named axes at every level. A page's gate is determined by the
current resolved address, so a coarser remap can change which finer page acts.
This is deliberate hierarchical address dependence, with no mutable reads.

After the final level, resolve once more and copy the complete sampled RGBA
pixel. An absent fill sample is `(0,0,0,0)`. Alpha therefore follows addressing,
including partial source pages. Spatial masking is applied last.

For red labels `0..7`, side 4, one level, X, full admission, `swap` gives
`[2,3,0,1,6,7,4,5]`, `fold-low` gives `[0,1,0,1,4,5,4,5]`, and two levels of
`fold-low` give `[0,1,0,1,0,1,0,1]`. These are separate analytical tests.

Default: side exponent 3, four levels, amount 160, alternating axes,
`fold-low`, all-content gate, threshold 128, phase zero, wrap boundary.

## Directional bitplane coupling

| Parameter | Kind / range |
| --- | --- |
| `plane_mask` | u64, 0..255; bits identify destination significance planes |
| `step_x`, `step_y` | i64, -64..64 |
| `plane_shift` | u64, 0..7 |
| `channel_shift` | u64, 0..2; cyclic RGB donor lane |
| `spacing` | `linear` or `dyadic` |
| `rule` | `replace`, `xor`, `majority` |

Process each selected destination bit `b=0..7` independently. Its distance
multiplier is `b+1` for linear spacing or `2^b` for dyadic spacing. The first
donor is at `(x+step_x*distance,y+step_y*distance)`. Majority additionally reads
the opposite donor `(x-step_x*distance,y-step_y*distance)`. Each donor resolves
X and Y independently with the ordinary boundary; fill contributes zero bits.

For RGB destination lane `c`, donors read lane `(c+channel_shift) mod 3` and
bit `(b+plane_shift) mod 8`. `replace` uses the first donor bit, `xor` uses the
destination input bit XOR the first donor bit, and `majority` emits one if at
least two of the destination input and both donor bits are one. Every read is
from the immutable stage input; processing a lower significance bit cannot
change the meaning of a later bit. Unselected bits and destination alpha are
exactly retained. Spatial masking follows complete reconstruction.

With least-bit values `[0,1,0,1,1]`, X step 1, channel/plane shift zero and
wrap boundary, replacement gives `[1,0,1,1,0]`; majority gives
`[1,0,1,1,1]`; XOR gives `[1,1,1,0,1]`. Zero plane mask is exact identity.
Coincident donors with zero lane/plane shifts make replacement or majority
exact identity; the equivalent XOR intentionally clears selected bits.

Default: upper three destination planes (`224`), step `(1,-1)`, no plane
shift, donor lane shift 1, dyadic spacing, majority, wrap boundary. The mask is
an unsigned ranged gene: score interpolation traverses explicit integer masks;
it does not promise monotonic perceptual strength between masks.

## Packet erasure and reconstruction

| Parameter | Kind / range |
| --- | --- |
| `tile_width`, `tile_height` | u64, 1..64 |
| `loss_256` | u64, 0..256 |
| `search_radius` | u64, 1..32, in packet-grid cells |
| `axes` | `horizontal`, `vertical`, `cross` |
| `reconstruction` | `nearest`, `linear`, `parity` |
| `retained_bits` | u64, 0..255; original RGB planes that survived the erasure |

The packet grid uses ceil-rounded width/height. A packet's gate value is the
integer round-half-up mean of immutable input luminance over actual pixels,
including partial edge packets. Named entropy uses root seed, stable instance
ID, purpose `temporal-corruption-erasure-packet-v1`, and words
`[packet_x,packet_y,tile_width,tile_height]`. The complete loss map is built
before reconstruction. An intact packet passes through unchanged.

For each missing packet, walk each selected ray left, right, up, down in that
fixed order. Search integer distances 1 through `search_radius`, resolving
candidate packet coordinates against the packet-grid extents with the chosen
boundary. The first surviving packet on a ray is that ray's donor. Missing
fill candidates are skipped; clamp or wrap may revisit a packet, but the
finite radius always bounds the search. An unavailable ray contributes zero.

For every destination pixel, retain its local packet coordinates when sampling
a donor. Resolve the resulting pixel coordinates against the actual image.
This second resolution matters for partial donor packets. A grid donor can
exist while its same-phase pixel is absent under fill; that sample is zero and
the donor's distance still participates in reconstruction.

The RGB reconstruction rules are:

- `nearest`: choose the available donor with smallest search distance; ties
  choose left, right, up, then down. No donor produces zero.
- `linear`: independently interpolate each opposing pair. With values `A,B`
  at distances `a,b`, use `(A*b+B*a+(a+b)/2)/(a+b)`. A single available donor
  supplies that axis. If both axes exist, use their round-half-up average;
  with no donors use zero.
- `parity`: XOR all available ray values. If the same physical packet occurs
  on multiple wrapped rays it participates multiple times; cancellation is
  intentional synthetic parity disagreement, not deduplication.

Combine each recovered byte with surviving source planes:
`(original & retained_bits) | (recovered & (255 XOR retained_bits))`.
Destination alpha remains exact, including hidden RGB under zero alpha. The
spatial mask is applied last. Zero loss and all retained bits (`255`) are
independently tested identity configurations. Total packet loss with no
surviving donors yields zero in each missing RGB plane, without unbounded
search or inventing a source sample.

For a one-row source `[10,200,220,70]`, 1x1 packets, amount 256, luma-high
threshold 128, zero retained planes and horizontal search, only the middle
two packets are erased. Linear reconstruction is `[10,30,50,70]`, nearest
is `[10,10,70,70]`, and parity is `[10,76,76,70]`.

Default: 16x8 packets, loss 144, search radius 8, cross directions, linear
reconstruction, retained low four planes (`15`), all-content gate, threshold
128, phase zero, wrap boundary.

## Bounds, memory and isolation argument

Each enabled operator validates canonical shape, byte count, format, version
and parameter ranges before output allocation or addressing. Direct executor
calls additionally reject input/output object aliasing. Input is borrowed
read-only; output and all private byte maps are owned by that invocation.
No global state, foreign process, document pointer, codec API, native packed
load, unsafe shift or arbitrary executable content participates.

The image ceiling is **4 Mi pixels** and the separate internal-work ceiling is
**64 Mi sample/search visits**. Both are inclusive; excess is an explicit
error. Let `N=W*H`, `G` be the packet-grid cell count, `R` the search radius,
and `D` be two or four selected directions:

| Operator | Private dynamic payload beyond the 4N-byte output | Conservative bounded visits |
| --- | --- | --- |
| Address fracture | `sum_l ceil(W/s_l)*ceil(H/s_l)` bytes | `N*levels + map bytes` |
| Bitplane coupling | zero | `N*popcount(plane_mask)*(majority?2:1)` |
| Erasure reconstruction | `G` bytes | `(G*R+N)*D`, plus N for a content gate |

Known neutral amount/retained-plane configurations allocate no map and have
zero counted nontrivial visits. Linear output copies and the shared mask pass
remain additional bounded work. The count describes pixel samples/page or ray
lookups, not the number of individual C++ arithmetic instructions.

`estimate_temporal_corruption_structural_cost` reports output, map bytes and
the bounded work before map allocation. Registry workspace hooks report only
the private scratch term; the integrated pipeline separately includes input,
output, retained histories and transition buffers. This accounts for working
buffers without misrepresenting payload sums as operating-system RSS.
Allocator/container bookkeeping and a fixed local object set below 1 KiB are
additional bounded implementation costs.

At the pixel ceiling, every image extent is at most 4 Mi. The largest page is
8192 pixels and the largest bitplane displacement is 8192 pixels. All logical
coordinates therefore stay far inside signed 64-bit range. Every host image
read follows two successful bounded axis resolutions. Every grid read follows
valid grid coordinates. Packet means sum at most 4096 luminance bytes; donor
weights are at most 32 and their denominator at most 64. Bit indices are
bounded to 0..7 before shifting. Size products are calculated only after the
validated 4 Mi-pixel admission. No artistic fault requires undefined behaviour.

Normal genome/project parsing, source identity, score replay, CPU-authoritative
export and the separate malformed-codec worker retain their previous contracts.
Changing any mapping, rounding, purpose string, identity words, traversal rule,
mask meaning or bound after adoption requires a new explicit version decision.

## Independent default identity witnesses

The separate reference
[tests/reference/temporal_corruption_structural_defaults.js](../tests/reference/temporal_corruption_structural_defaults.js)
uses ordinary integer coordinates and BigInt for the existing unsigned64
entropy equations. It does not call the C++ implementation. Its SHA-256 is
checked against the empty-string and "abc" vectors before producing these
expectations; the C++ contract suite independently checks the same identities.

The source is 17x13. For row-major pixel ordinal p, RGB is
((47p+5) mod 256, (31p+91) mod 256, (83p+173) mod 256), and alpha cycles
through [0,1,127,255]. Root seed is 0123456789abcdef; instance ID is
0000000012345678000000009abcdef0. All operators use the explicit defaults
documented above. These are source-domain pixel identities, not file hashes.

| Witness | Canonical pixel identity |
| --- | --- |
| Source | a43cd6551fe32ac18a6fa2de4619f516df788a7df89d1122103693afd4465990 |
| fault.address-fracture | 54a75cb4b084597256471d748d37db9dac5b69567e88a11d2d24286c0f40f97a |
| fault.bitplane-coupling | d73fb60a9f24a0c309795e4d87253bc9f146d14fd8d79e8cbebaa705868f6a03 |
| fault.erasure-reconstruction | 3bf2350f60d55b4aacbf2625c4e476a980b3bcab4c6ff3aae8298c1e01f71efe |

The optional structural probe and its matching Python packager in
tests/reference render matched source/seed/extent studies, retain every
attempted condition and record all three render timings. Individual PNG
packaging requires byte-exact decoded RGBA equality and source/genome/output
identity checks; contact sheets remain presentation images. Those studies do
not establish temporal motion or native interaction qualification.

## Qualification

The dedicated suite has hand-derived routing, binary-plane, missing-packet,
cross-axis and partial-donor vectors. It compares 360 joint parameter cases
per operator with structurally independent references: on-demand arithmetic
pages, materialized binary planes, and dense per-pixel donor searches. It also
checks all shared mask modes and inversion, hidden RGB/alpha, every declared
enum and numeric endpoint, missing/wrong/extra parameters, future versions,
singleton/narrow/odd extents, neutral reconstruction, repeated replay, strict
genome roundtrips, input immutability, direct-call alias rejection, malformed
image storage and preallocation resource rejection.

Actual compilation, test, sanitizer, artwork and performance receipts are
reported by the mission's integrated qualification record. A source checkpoint
or successful compile alone is not a complete test result, Windows interaction
qualification or owner artistic admission.
