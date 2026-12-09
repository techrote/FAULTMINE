# Temporal corruption: frozen edition 2 curation

Experimental / Draft / HOLD. This is an additive authored campaign edition,
not an operator, source-generator, macro, genome or entropy contract change.

The curation source was frozen as Git blob
240f28af9ff36c0472ec1c06b441a2afb28f603c before reviewing any edition 2
frames. The supervising parent chooses whether to admit individual results
after actual sequence inspection. This document records hypotheses, including
negative evidence; it does not claim the refinement has improved the art.

## Evidence reviewed before the freeze

Specialist A inspected all twenty actual edition 1 contact previews from
GitHub Actions job 147904702788. The underlying CPU campaign is 384x256,
root seed 20261208, 96 frames per study. The twelve sampled ticks are
0, 8, 17, 25, 34, 43, 51, 60, 69, 77, 86 and 95. Contact review establishes
visible differences at those ticks; it does not substitute for watching all
96 frames or using the native application.

| Edition 1 study | Observed visual evidence | Proposed disposition before edition 2 |
| --- | --- | --- |
| 01 vault-ignition | A local lesion spreads through a legible arch and its central bay, then substantially recedes | Strong candidate; retain |
| 02 tidal-fracture | A local central disturbance interrupts an already dense contour field | Retain as a source-dependence comparison; weaker subject separation |
| 03 terrace-fever | Buildings remain legible while a local disturbance spreads and recedes | Strong candidate; retain |
| 04 woven-refractory | Repeated motifs dominate; the moving seam is narrow and often nearly invisible in the contact | Refine front breadth and persistence |
| 05 orchard-afterimage | A narrow travelling tear crosses the arch; structure survives | Controlled comparison, potentially redundant with stronger fracture pieces |
| 06 spectral-lesion | A clean ramp, ring and cross reveal moving tears and subsequent recovery directly | Strong analytical artwork candidate |
| 07 vault-attrition | Coherent architecture alternates with dark vacancy, fragment return and reconstruction | Strong candidate; retain the actual instability |
| 08 tidal-reconstruction | Much of the middle and late contact becomes dense grain on a dense source | Restage and slow/localize memory loss |
| 09 terrace-relapse | Strong coherent wavy architectural collapse; the raster stage appears visually dominant | Require a matched raster-only control before crediting the new memory |
| 10 woven-bitplanes | Motif geometry is largely preserved; broad changes resemble even colour shifts | Detune donor spacing from motif periods |
| 11 spectral-memory-cut | Old-source traces and the new arch interact across an explicit source cut | Keep with 12 as a meaningful state-boundary pair |
| 12 spectral-memory-reset | The explicit reset changes the transition and later reconstruction compared with 11 | Keep as the matched reset control |
| 13 vault-fracture-morph | Architecture develops substantial page-like fractures and unstable central reconstruction | Strong morph candidate |
| 14 city-repair-morph | Buildings dissolve into sparse fragments, then large aligned reconstruction errors | Useful degeneration trajectory; no claim of recovery |
| 15 woven-bitplane-morph | Much of the contact remains an even repeated lattice | Restage on a clean geometric ramp and detune planes |
| 16 contour-relapse-morph | Fine source detail degenerates toward dense grain and smear | Remove pitch/roll escalation; localize and slow memory |
| 17 vault-excavation | Controlled but small central changes, weaker than 13 | Enlarge structural page errors and retain an intact spatial comparison |
| 18 city-excavation | Distinct episodes of coherent city, vacancy, fragments and reconstruction | Strong excavation candidate |
| 19 woven-excavation | Mostly a narrow moving colour seam over unchanged repeated motifs | Broaden the front and restage on the clean ramp |
| 20 contour-excavation | Large dark losses occur, but dense grain often dominates the surviving field | Coarsen and localize packet loss; slow temporal erosion |

The field-period problem is concrete. The woven source has 48x32-pixel cells
at this campaign resolution. Edition 1's phase-2 dyadic bit-5 donor with
step (3,1) is displaced by (96,32), exactly two by one cells. Higher dyadic
planes align with larger integral cell offsets. Much of the geometry is
therefore preserved while channels and tones change. This is useful negative
evidence, not evidence that the operator is universally weak.

## Additive edition boundary

The caller invokes refine_temporal_corruption_study only for an explicitly
selected edition 2, after the old envelope has been computed. Morph and
excavation workflows refine their declared endpoint or anchor genomes before
generating their existing trajectories. Edition 1 does not call the function.

The function receives and returns an ordinary Genome by value. It preserves
root seed, schema and engine versions, operator ordering, enabled flags,
stable instance IDs, type IDs, type versions and parameter key sets. Only
existing typed parameter values change. An absent key or wrong parameter kind
throws an explicit error. Phase must be 0..3; unknown ordinals are no-ops.

Ordinals in code are zero-based. Only 04, 08, 10, 15, 16, 17, 19 and 20 are
refined. Three source restagings are explicit:

| Study | Original source | Edition 2 source | Edition 2 directory label |
| --- | --- | --- | --- |
| 08 | tidal-contours | spectral-ramp | ramp-reconstruction |
| 15 | woven-garden | spectral-ramp | spectral-bitplane-morph |
| 19 | woven-garden | spectral-ramp | spectral-front-excavation |

The other source families and their source-generator meanings remain exact.
These three restaged comparisons intentionally change the source; do not
describe them as source-matched edition 1/2 tests. Their source identities and
recipes belong in the edition 2 campaign plan.

## Frozen front and bitplane changes

A four-value array below is indexed by authored phase 0, 1, 2 or 3.

### Studies 04 and 19: broad directional front

The excitable stage uses line seeding at (32,128)/256, radius 9, rightward
propagation, spread 3, activation threshold 64, coupling 96 and charge decay
16. Active duration is 8 ticks and refractory duration is 20. Clock periods
are [2,1,1,1], address steps [0,7,19,0], XOR masks [0,0,0,0], recovery weights
[256,24,24,256], trigger threshold zero and fill boundary. The subsequent
channel-time stage uses green delay 1 and blue delay 2.

The hypothesis is a broad, persistent spatial tear with readable afterimage,
rather than a small chromatic seam. Removing XOR makes the address dynamics
easier to judge. Fill allows the front to leave the canvas instead of relying
on wrap recurrence. Study 04 keeps the woven source; 19 exposes the same
mechanism on the ramp, ring and cross.

### Studies 10 and 15: significance-dependent detuned donors

Bitplane coupling uses linear spacing, majority, channel shift 1, plane
shift zero, clamp boundary, masks [0,96,224,0], X steps [0,2,5,0] and Y steps
[0,1,3,0]. At phase 2 the three significant planes sample offsets
(30,18), (35,21) and (40,24). None reproduces the old exact woven-cell
alignment. Intermediate integer masks remain explicit bit selections; they
are not described as a perceptually monotonic strength slider.

The preceding excitable stage changes to a central point seed, radius 6,
spread 3, all directions, 6 active and 24 refractory ticks. Address steps
are [0,3,9,0], XOR remains zero, recovery is [256,32,32,256] and the input
event trigger is zero. Existing envelope clocks remain in place.

Study 10 asks whether the lattice develops different geometry when donor
phases differ. Study 15 makes the same representation mechanism visible on
a smooth geometric source. Both remain hypotheses until actual rendering.

## Frozen packet and memory changes

### Studies 08 and 20: spatially coherent loss

Both packet stages use 16-pixel tile width, radius 4, all-content gate,
fixed field phase zero and no retained original RGB bitplanes. Fixing field
phase makes a changing loss amount admit or release a nested set of packets,
instead of sliding the probability field at the same time.

| Study | Tile height | Loss amounts | Directions | Reconstruction | Mask |
| --- | --- | --- | --- | --- | --- |
| 08 | 16 | [0,40,96,0] | cross | linear | ellipse threshold 128 |
| 20 | 24 | [0,40,88,0] | vertical | nearest | ellipse threshold 144 |

The following memory stage uses the same ellipse, a 32-pixel initial-state
cell, initial stress zero and initial variation 24. Clock period is one,
neighbour coupling 64, event trigger zero, failure threshold 96 for 08 or
112 for 20, recovery threshold 16 and all RGB bitplanes subject to memory.
Age periods are 16 for 08 and 24 for 20, rather than the old envelope's 4.

Decay weights are [256,254,250,256]. Damage increments are [0,2,5,1] for 08
and [0,3,5,1] for 20. Repair rates are [16,16,24,64] and repair mixes
[256,160,192,256]. Study 08 X/Y displacements are [0,0,1,0]/[0,1,1,0].
Study 20 keeps X displacement zero and uses Y [0,1,2,0].

The hypothesis is an identifiable damaged region, coarser missing geometry
and a slower failure/reconstruction cycle, with undamaged surrounding context.
Study 20 retains its original busy source so that localized structure can be
compared directly with the global collapse of edition 1.

### Study 16: separate raster deformation from memory degeneration

The raster stage keeps the original source and period, but horizontal sync
amplitude becomes [0,3,9,0], line pitch delta and roll remain zero, and field
offset becomes [0,1,3,0]. The memory stage uses the study-20 recipe with ellipse
160, age period 32, decay [256,255,253,256], no X/Y displacement and bit mask
248. Lower three planes therefore follow current input.

The hypothesis is coherent retention of earlier raster shapes instead of
immediate fine-grained smear. A matched raster-only control is still needed
to attribute any additional visual behaviour to memory.

### Explicit final reconstruction

For refined memory studies 08, 16 and 20, phase 3 uses failure threshold 1,
recovery threshold 0, neighbour coupling 0, damage increment 1, repair rate 1
and repair mix 256. A nonrepairing cell necessarily enters the repair latch;
a repairing cell reconstructs during that step too. The result equals the
current stage input, while the bounded private state is still retained.
This authors a visible recovery through ordinary parameters; it does not
silently clear history. A direct test exercises arbitrary valid ages,
damage values and both latch values and requires exact RGBA equality.

For morphs or excavations that use only phases 0/2 or the phase-1 anchor,
this final reconstruction phase is not invented. Their original trajectory
layout and semantics still determine which phases actually occur.

## Frozen structural contrast in study 17

The address stage uses page exponent 5, three levels, alternating axes,
carry-positive routing, all-content gate, field phase zero and fracture
amounts [0,112,192,0]. Both address and excitable stages use a left mask with
threshold 159, retaining the rightmost 37.5 percent as an intact comparison.

The excitable stage uses point seed (96,128)/256, radius 6, spread 2 and six
active ticks. Address steps are [0,4,10,0], XOR remains zero, and recovery
weights are [256,64,32,256]. Other original controls remain present.

The hypothesis is larger coherent wrong-page architecture with a stable
spatial reference, addressing the weak central changes in edition 1.
It does not alter the excavation's temporal gene-family policy or v1
mutation addresses.

## Qualification and subsequent review

The focused Release build used the parent's integrated d34fc2a core archive.
It passed 534 curation checks: all twenty ordinals and four phases, ordinary
genome validity, existing typed key sets, stable IDs/order, eight-tick
execution, exact unchanged non-targeted studies, neutral initial frames,
detuned parameter constants, explicit source/name routing and arbitrary-state
final recovery.

The curation source itself was compiled with C++20, -O2, -Wall, -Wextra,
-Wconversion, -Wsign-conversion, -Wpedantic and -Werror. This does not claim a
Windows physical interaction test or a sanitizer result. Hosted integration,
edition 1 exact replay and edition 2 fresh replay remain separate gates.

The independent structural probe additionally rendered twenty matched
320x208 conditions across two original source families, with three repeated
CPU render identities each and twenty exact PNG-to-RGBA checks. Its inspected
contact sheets and all timings are retained under the structural-studies
audit. Those stills support specific parameter reasoning: carry routing made
coherent wrong-neighbour structures, middle/high bitplanes produced increasing
interference, and dense parity reconstruction was a negative control. They do
not certify the temporal compositions above.

After edition 2 is rendered, keep its images and judgments alongside this
frozen hypothesis record. Improvements, regressions and unchanged results
must all remain visible in the selection trail.

## Edition 2 observed outcomes

The frozen curation was then rendered as actual 96-frame CPU studies. A real
ENOSPC interruption left study 19 incomplete at 80 frames; no complete-art
claim was made at that point. After the supervising parent resumed generation,
studies 19 and 20 each had 96 frames, their contact sheets existed, and the
campaign completion record was present.

Specialist A inspected all eight refined contact sheets, plus nineteen
full-resolution adjacent frames: 04 at ticks 31..33, 08 at 58..60, 15 at
58..61, 17 at 59..61, 19 at 31..33 and 20 at 58..60. An independent Python
check decoded those images and three additional contact-sampled frames,
reconstructed the exact source-domain SHA-256, and required equality with
the C++ output receipt. It also checked each referenced immutable source.
All 22 output/source checks passed. This inspection is recorded in
audit/temporal-corruption-002/curation-review.json. It is neither full
96-frame playback nor native Windows interaction qualification.

| Study | Observed outcome against frozen hypothesis | Selection recommendation |
| --- | --- | --- |
| 04 woven-refractory | The band is visibly wider and actually stretches/reconstructs motif geometry. Adjacent ticks show steady spatial progression with a long trailing image. Repetition still limits the composition. | Secondary controlled-propagation study |
| 08 ramp-reconstruction | A legible annular region darkens, develops coarse packet geometry, reorganizes and repairs, while surrounding calibration geometry remains readable. Tick 95 is byte-identical to the source. | Primary candidate; improvement includes the declared source restaging |
| 10 woven-bitplanes | Donor detuning changes motif geometry and gives a spatially expanding central disturbance. Peak neon plane interference sometimes overwhelms the subject. | Reserve/contrast study; higher diversity is not sufficient for selection |
| 15 spectral-bitplane-morph | Broad significance bands remain coherent around the ring and cross while a distinct diamond-shaped rupture expands from the centre. Adjacent frames preserve structure while the front develops. | Primary candidate |
| 16 contour-relapse-morph | Reducing aggressive raster/age controls limits global collapse, but the dense source still reads mainly as changing texture. The added memory is difficult to separate visually from the raster stage. | Negative evidence; require the matched raster-only control for attribution |
| 17 vault-excavation | Clear wrong-page architecture on the left is balanced by intact geometry on the right. A fine evolving rupture develops within it. The explicit clock produces real held pixels between advancing ticks. | Primary candidate despite only 48 distinct outputs in 96 ticks |
| 19 spectral-front-excavation | The clean ring and cross reveal a three-pixel advancing front and layered afterimage at adjacent ticks 31..33. It is a strong explanatory control, but remains compositionally simpler than the primary candidates. | Secondary controlled-propagation study |
| 20 contour-excavation | A bounded elliptical damaged region retains readable contour topology, avoiding the previous global grain. The dense source still limits visual separation of the evolving packet structures. | Reserve; useful same-source improvement with a clear limit |

Study 08's final output and source both have identity
80ef21911785c4b6c89d4542dc6d097e25e249c03e1b6ab1a20a3735273864b8.
Its score identity is
d490e278f56547b1bd0d9647c626dd5bd5212a569d92494188694e759553bb3f.

Study 15's score identity is
4aaea22fb54c8f3a4ddde6d7add371e3b1c78b5f938c44ce3d53ab4b25d07cfc.
Study 17's score identity is
855fc094900e8289fc7e5413bc881efa1458b5365a241c91bd507fc8201c6ee5.
For 17, ticks 60 and 61 share output identity
d742348f2ad4abed2a72bd478ffa4af46ef5b573319d7d60ce9deeb5bf4742ab
while retaining distinct frame receipts. This supports the declared clock
semantics, and explains why distinct-image counts should not stand in for
aesthetic judgment.

The primary additions are therefore 08, 15 and 17. Earlier strong candidates
01, 03, 06, 07, 13 and 18 remain relevant; 11/12 remain a paired source-cut
and reset comparison. Secondary and negative studies remain in the evidence
rather than being deleted to inflate the apparent success rate. No curation
parameter or operator meaning was changed after this inspection.
