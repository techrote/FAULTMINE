# Temporal Corruption 002: bounded artificial-memory dynamics

Status: experimental / Draft / HOLD. These type-version 1 operators are explicit research types. Their minimum topology insertion policy is 3; they do not change historical policy 1 or policy 2 operator populations, addresses, defaults, genome identities, or golden vectors. Production admission and physical native Windows review remain owner decisions.

## Scope and relationship to the existing contracts

This increment adds two interacting temporal mechanisms:

- temporal.excitable-fracture: a local excitable field with charge accumulation, synchronous directional propagation, refractory time, event activation, address displacement, and gradual recovery.
- temporal.memory-reconstruction: an age and damage field with two-threshold recovery, spatial stress diffusion, bitplane loss, carried-image transport, and state-conditioned reconstruction.

Each operation receives the ordinary current pipeline image. It may read only that image, its own prior operator output, and its own immutable prior control field. Its output becomes the next operator's input at the same tick; its retained state affects its own later ticks. There are no process-global state, wall-clock reads, preview-rate inputs, random device calls, external decoder calls, or unbounded event queues.

The original engine contract, canonical genome schema, source normalization, logical addressing helpers, ordered-parent lineage, and named entropy derivation remain authoritative. New names and new type-versioned field layouts are additive. Existing malformed-codec containment is not used or relaxed.

Ordinary generic operator controls edit every parameter below. Ordinary genome/project persistence records the parameters and instance identity. Authored Score keyframes provide parameter envelopes; source and reset cues control explicit state continuity. State pixels are disposable replay state, never authoritative provenance or a hidden project input.

## Tick, state ownership, and clocks

Frame zero, or the first evaluation after an explicit reset, initializes a field and returns the incoming image byte for byte. Initialization occurs even if the global frame is not divisible by the operator's clock.

After initialization, a field update occurs exactly when:

~~~
global_frame % clock_frames == 0
~~~

Other frames hold the previous field and selected feedback RGB. Current input alpha is always preserved. The memory operator also forwards all protected RGB bitplanes on held frames. The mask is evaluated against the current input on every frame: an unselected pixel forwards the current input and clears its local field.

An update reads the entire old field and writes a distinct new field. No pixel observes another pixel's just-written state. A reset discards both retained images; it does not rephase the global clock. Pause and repeated same-frame preview requests do not perform a new canonical tick. Backward seeks reconstruct from frame zero; forward cursor seeks execute every missing canonical tick. Independent replay is the reference.

An OperatorTemporalState for either new type contains exactly:

| Member | Meaning |
| --- | --- |
| previous_output | One owned canonical RGBA8 image of the operator's preceding output |
| private_field | One shared_ptr<const ImageBuffer>, privately owned by this instance; four opaque control bytes per pixel |
| history | Empty; no additional chronological history |

The private field uses canonical canvas allocation and stride, but its four bytes are control data, including a luma sample in the fourth byte. It is never submitted as artwork. It must have exactly the incoming image's dimensions, format, stride, and byte count. The prior output has the same requirements. Partial state, an unexpected history vector, invalid latch values, or simultaneous active and refractory phases are errors.

The state is constructed inside the operator and published through a const shared pointer. The engine validates the returned state and its declared capacity before adopting it. Failure after an earlier operator has advanced in a score tick discards the whole cursor state. Callback exceptions also clear cursor histories and release its reentrancy guard.

## Shared spatial masks and boundary rules

All numeric parameters are typed integers; wrong types, missing required values, unsupported choices, and out-of-range values are rejected before initialization.

| Parameter | Range / choices | Default |
| --- | --- | --- |
| mask_mode | all, none, left, top, checker, luma, bitplane, noise, ellipse | all |
| mask_threshold | unsigned 0..255 | 128 |
| mask_scale | unsigned 1..256 | 16 |
| mask_invert | Boolean | false |
| boundary | wrap, clamp, fill | wrap |

The masks use the existing Renaissance spatial predicate:

- left selects x * 256 < width * (threshold + 1); top applies the same comparison to y and height.
- checker selects even parity of floor(x / scale) + floor(y / scale).
- luma selects Y >= threshold.
- bitplane selects bit threshold modulo 8 of Y.
- noise selects low_byte(named_seed) <= threshold for words [floor(x / scale), floor(y / scale), scale], using purpose renaissance-spatial-mask-v1.
- ellipse maps pixel centers into the existing signed 256-unit normalized coordinates and accepts nx² + ny² <= threshold * 256.
- all and none are constant predicates; inversion complements any predicate.

Integer luma is floor((54R + 183G + 19B + 128) / 256).

For these two new temporal types, the mask is a control-state barrier: unselected cells have zero charge/age, phase/damage, and refractory/latch bytes, with last_luma set to current Y. Neighbor state is read only when the corresponding current-input neighbor is selected. This differs deliberately from earlier Renaissance output-only masking and is confined to the new type IDs. A previously erased cell may become active later through ordinary events or selected neighbors; seeding is initialization only.

Image sampling has its own boundary policy. wrap uses Euclidean wrapping, clamp maps to the nearest owned edge pixel, and fill supplies RGB zero for a missing sample. A positive displacement uses source = destination - displacement, consistent with the accepted logical-address contract. A mask is not a restriction on reading otherwise owned feedback pixels: displaced artwork can sample across a mask edge while control-field coupling cannot cross an unselected nearest-neighbor cell.

Alpha always comes from the current, colocated input pixel, including fill samples and held frames. Transparent RGB is not discarded or normalized.

## Excitable fracture parameters

| Parameter | Type and admitted range | Default | Meaning |
| --- | --- | --- | --- |
| clock_frames | unsigned 1..64 | 1 | Global field update interval |
| spread_pixels | unsigned 1..16 | 2 | Neighbor sampling distance |
| activation_threshold | unsigned 1..255 | 64 | Charge needed to enter active phase |
| charge_decay | unsigned 0..255 | 16 | Subtracted from idle charge before excitation |
| coupling | unsigned 0..255 | 96 | Charge contributed by each enabled active neighbor |
| active_ticks | unsigned 1..255 | 4 | Active countdown loaded on excitation |
| refractory_ticks | unsigned 0..255 | 24 | Countdown after the active phase |
| trigger_threshold | unsigned 0..255 | 48 | Luma event threshold; zero disables events |
| seed_mode | point, line, luma, noise, none | point | Initial disturbance |
| seed_x_256 | unsigned 0..256 | 128 | Horizontal seed center on the inclusive extent |
| seed_y_256 | unsigned 0..256 | 128 | Vertical seed center |
| seed_radius | unsigned 0..128 | 4 | Point radius, line half-width, or noise-cell scale minus one |
| seed_threshold | unsigned 0..255 | 192 | Luma/noise threshold |
| direction | all, horizontal, vertical, right, down | all | Enabled incoming-neighbor directions |
| address_step | signed -128..128 | 6 | Active-state feedback displacement |
| xor_mask | unsigned 0..255 | 64 | RGB XOR after displaced sampling |
| recovery_256 | unsigned 0..256 | 32 | Current-input contribution while inactive |

The field bytes are [charge, active_remaining, refractory_remaining, last_luma].

Initialization writes current luma everywhere and zero state except selected seeds, whose active_remaining is active_ticks. The visible frame is still the unchanged input. A point center is floor((extent - 1) * seed_coordinate / 256); its inclusive circular radius uses squared integer distance. A line is horizontal for direction vertical/down and vertical otherwise. Luma seeds use Y >= seed_threshold. Noise uses purpose temporal-corruption-fracture-seed-v1 and words [floor(x / (radius + 1)), floor(y / (radius + 1)), radius + 1]; its low seed byte must be >= seed_threshold.

Each update uses the old field:

1. If active_remaining is nonzero, decrement it; reaching zero loads refractory_ticks. Charge becomes zero.
2. Otherwise, if refractory_remaining is nonzero, decrement it and clear charge.
3. Otherwise, subtract charge_decay with saturation at zero. Add coupling for each active enabled neighbor and add 255 if the nonzero trigger threshold is met by abs(current_luma - last_luma). Clamp the result to 255. Charge meeting activation_threshold becomes active_ticks and charge resets to zero.
4. Store the current luma sample.

The four candidate neighbors are left, right, up, and down at spread_pixels distance. all enables four; horizontal enables left/right; vertical enables up/down; right reads only the left neighbor; down reads only the upper neighbor. Boundary resolution precedes mask selection. A clamped or wrapped neighbor can be the cell itself on a small canvas; that is defined behavior.

An active output samples the previous operator output at displacement:

~~~
dx = (left_active - right_active) * address_step
dy = (up_active   - down_active)  * address_step
~~~

If both values are zero, dx is address_step except for vertical/down directions, which use dy. Each sampled RGB byte is XORed with xor_mask. Inactive output blends the colocated previous output toward the current input:

~~~
blend(old, input, w) = floor((old * (256 - w) + input * w + 128) / 256)
~~~

The active decision uses the updated countdown. Consequently an initialized active_ticks=1 seed is invisible on its first advancing frame but can excite its neighbor from the old field. A newly excited cell is visible immediately. This edge behavior is intentional and testable; active_ticks is a state countdown, not an assumed count of visible initialization frames.

This system can support traveling fronts, refractory gaps, recurrent waves with wrapping, delayed charge accumulation, and local event cascades. An all-active initial field, very high coupling, or very low threshold can produce broad collapse; those are controlled parameter regimes, not automatically selected artworks.

## Memory reconstruction parameters

| Parameter | Type and admitted range | Default | Meaning |
| --- | --- | --- | --- |
| clock_frames | unsigned 1..64 | 1 | Global update interval |
| age_period | unsigned 1..255 | 12 | Age updates per additional lost low bitplane |
| decay_256 | unsigned 0..256 | 252 | Retained feedback amplitude while aging |
| failure_high | unsigned 1..255 | 160 | Damage threshold entering recovery |
| recovery_low | unsigned 0..254 | 24 | Damage threshold leaving recovery |
| damage_rate | unsigned 0..255 | 3 | Aging-state damage increment |
| repair_rate | unsigned 1..255 | 12 | Recovery-state damage decrement |
| repair_mix_256 | unsigned 1..256 | 96 | Current-input contribution during reconstruction |
| neighbor_coupling | unsigned 0..255 | 96 | Stress diffusion toward neighboring damage |
| trigger_threshold | unsigned 0..255 | 48 | Luma-change threshold; zero disables events |
| memory_dx | signed -128..128 | 1 | Aging-state feedback transport |
| memory_dy | signed -128..128 | 0 | Aging-state feedback transport |
| bit_mask | unsigned 0..255 | 255 | RGB bitplanes affected by the system |
| initial_stress | unsigned 0..255 | 0 | Initial damage base |
| initial_variation | unsigned 0..255 | 64 | Inclusive seeded variation |
| cell_size | unsigned 1..256 | 8 | Initial variation cell dimensions |

recovery_low must be strictly less than failure_high. A zero-width or reversed hysteresis interval is rejected at preflight, including frame zero.

The field bytes are [age, damage, recovery_latch, last_luma]. The latch is exactly zero or one.

Initialization computes damage = min(255, initial_stress + uniform_below(initial_variation + 1)) for each selected cell. The accepted named stream uses purpose temporal-corruption-memory-initial-v1 and words [floor(x / cell_size), floor(y / cell_size), cell_size], addressed by root seed and instance ID. All pixels in an initial cell therefore share the same deterministic variation. Age is zero; the latch is one exactly when damage >= failure_high.

An update averages old damage from four immediate axis neighbors. Missing or unselected neighbors contribute zero, with a fixed denominator of four. The signed coupling term is:

~~~
coupling_delta = ((floor(neighbor_damage_sum / 4) - old_damage) * neighbor_coupling) / 256
~~~

The final signed division truncates toward zero. The event term is the absolute luma change if the nonzero threshold is met; otherwise it is zero.

~~~
new_damage = clamp(old_damage + coupling_delta + event
                   + (old_latch ? -repair_rate : damage_rate), 0, 255)
new_latch = old_latch ? (new_damage > recovery_low)
                      : (new_damage >= failure_high)
repairing_this_update = old_latch || new_latch
new_age = repairing_this_update ? 0 : min(old_age + 1, 255)
~~~

Entry into recovery and the last recovery update both reconstruct. This gives useful hysteresis without a frame of premature decay on threshold exit.

While repairing, the candidate RGB is blend(previous_colocated, current_input, repair_mix_256). While aging, sample the displaced previous output, apply floor((sample * decay_256 + 128) / 256), then clear the lowest min(7, floor(age / age_period)) bits. At least the most significant bit remains addressable even at maximum age; amplitude decay can still remove it.

The final RGB is:

~~~
(input & (255 ^ bit_mask)) | (candidate & bit_mask)
~~~

This routing also applies on held clock frames, with the previous output as candidate. bit_mask=0 is therefore an exact current-input control even when the source changes between updates. Alpha always follows the current input.

This mechanism can produce carried ghosts, age-dependent quantization, spatially uneven repair waves, synchronized or competing recovery cycles, and recurrent erosion/reconstruction. Source changes may add damage while retaining the preceding image when the score cue explicitly carries history.

## Composition and authored temporal behavior

Stack order is semantic. A structural representation fault before either system changes the instantaneous image, the luma event stream, and masks. A structural fault after a temporal system alters the downstream appearance and any later temporal process. Two memory instances have separate fields even when their parameters match; distinct instance IDs also separate entropy addresses.

Useful authoring controls include:

- A quiet initialization period obtained through a slower clock, zero seed, or an upstream envelope that changes luma later.
- Directional fracture propagation around a masked void, compared with the same source and seed at a wider neighbor distance.
- Slow age loss with low damage_rate, followed by explicit changes to repair_rate or repair_mix_256.
- Two instances with different clocks, thresholds, and masks whose output/event coupling produces longer recurrence.
- A source cut with reset_history=false to reconstruct an earlier image into a new source; the corresponding reset cue is a matched recovery control.

The ordinary Score representation is the editable trajectory, and each canonical frame receipt binds the score, exact source, evaluated genome, explicit frame index, and output identity. A contact strip is a comparison aid. It cannot by itself establish temporal behavior, quality, or native usability.

## Retained state, transient memory, and work ceilings

The inherited ceilings remain:

| Budget | Limit |
| --- | --- |
| State slots per operator | At most 8 canvas-sized images, counting previous_output, chronological history, and private_field |
| Retained state per operator | 64 MiB |
| Aggregate retained state | 256 MiB |
| Explicit bounded replay | 4096 ticks, including warmup |
| Pixel-operator visits | 512 Mi visits |

Each new temporal type retains two images, so an admitted source for either has at most 32 MiB of RGBA8 payload. This is a consequence of sharing the existing 64 MiB state ceiling, not an increase to it.

New operators with an explicit workspace estimator also opt the request into a conservative 512 MiB peak pixel-buffer ceiling. This is a distinct, stricter experimental working-set contract; it does not reinterpret or relax retained-history limits. Legacy-only acceptance and canonical pixels remain unchanged. In a mixed stack, conservative known working buffers for existing built-ins are included.

OperatorWorkspaceEstimate excludes ordinary input/output and reports scratch_bytes, transition_bytes, and private_field_bytes. private_field_bytes is a subset of retained_history_bytes. Each new temporal type declares zero extra scratch, transition_bytes=2F for the new retained output plus new field, and private_field_bytes=F, where F is one canonical RGBA8 canvas. Old retained state remains charged until replacement.

For a fixed pipeline:

~~~
peak = source F
     + sum(maximum retained state per enabled instance)
     + current/output 2F
     + max(operator scratch + newly allocated transition state)
~~~

One new temporal instance therefore reports 7F: source F, retained 2F, and transient 4F. This accounts for simultaneous old and new state.

Score preflight includes the entire immutable source bank and the sum of each instance's maximum retained allocation over the requested prefix. Cursor preflight covers its entire finite duration. A cursor adds two further image slots for the cached output and one returned snapshot; with one source and one new temporal operator it reports 9F. Additional caller-retained snapshots are external ownership and are not silently treated as free. Streaming callbacks borrow an image only until return.

The report is a bound on counted pixel payload, not process RSS. Allocator headers, typed parameter objects, cursor plans, framework state, and file buffers are not disguised as pixel bytes. They remain governed by the existing object/count/serialized-plan limits or their owning subsystem. The separate temporal-analysis consumer has its own bounded memory report; a native operation must combine simultaneously owned budgets.

All aggregate additions and scratch/transition sums are checked for size overflow. The returned field must match its declared private-field allocation, not merely fit within total history. Bad executor output cannot be adopted into the cursor.

## Defined arithmetic and owned-address argument

Canonical image validation precedes allocation and indexing. The new per-operator state restriction bounds total pixels to 8 Mi. A coordinate is always enumerated inside the input width/height, or obtained from the accepted checked logical-address resolver. The byte offset is (y * width + x) * 4, using unsigned 64-bit intermediate arithmetic and a size_t conversion only after canonical byte-size validation. The only channel offsets are 0, 1, 2, and 3.

Signed displacements are at most 128 in magnitude. Directional state differences are -1, 0, or 1. Seed-coordinate products, squared distances, normalized ellipse coordinates, neighbor sums, damage differences, and all weighted blends fit their explicit integer widths under the validated canvas bound. Bit shifts have counts limited to 0..7. Rounding is specified above; unsigned byte conversion follows explicit clamping or a proven 0..255 result.

Fill returns an absent sample rather than an unchecked address. The caller input, previous output, and prior field are const. Direct-executor calls that alias output with input or prior storage, or alias previous and next state objects, are rejected before writes. The only stores target newly allocated, size-checked output and field images. There is no pointer arithmetic over unowned storage, reinterpretation of a serialized file as a pointer, arbitrary code execution, external malformed-file creation, or cache/document write.

These statements rely on the implementation and admitted inputs, not on an assumption that adversarial state is well formed. Returned-state guards and tests cover malformed stride, wrong extent, missing private storage, nonbinary latch, contradictory excitable phases, excess slots, and underdeclared capacity.

## Analytical fixtures and qualification record

The regression file tests/temporal_corruption_temporal_tests.cpp contains small independently calculable sequences, not self-generated output assertions.

A five-pixel grayscale line [0,32,64,96,128] with a left seed, one-sided nearest-neighbor coupling, active_ticks=2, refractory_ticks=2, zero displacement, XOR 128, and immediate inactive recovery produces:

| Frame | RGB values across the line |
| --- | --- |
| 0 | 0, 32, 64, 96, 128 |
| 1 | 128, 160, 64, 96, 128 |
| 2 | 0, 32, 192, 96, 128 |
| 3 | 0, 32, 64, 224, 128 |
| 4 | 0, 32, 64, 96, 0 |
| 5 and 6 | 0, 32, 64, 96, 128 |

The scalar hysteresis fixture starts at 200 with decay 128/256, damage +2, high=4, low=1, repair -2, repair mix 128/256, no transport/coupling/event/variation, and age_period=255. Frames 0..6 are 200,100,150,175,188,94,147.

The age-only fixture begins at 255, keeps amplitude, suppresses damage/events/variation, and uses age_period=1. Frames 0..8 are 255,254,252,248,240,224,192,128,128.

A two-cell clamp-boundary damage fixture starts [100,0] and uses coupling 128/256; its next damage is [88,12]. This distinguishes synchronous old-field reads and signed division toward zero from an in-place or floor-toward-negative implementation.

Additional tests cover all masks and complements, every numeric endpoint, invalid numeric/choice values, one-pixel and odd canvases, extreme displacements, alpha, current-source protected bitplanes on held ticks, runtime-field immutability, source tamper/missing input, global clocks after reset, independent replay/stream equality, exact score receipts, pause, repeated seeks, targeted reset, bypass/re-enable, cancellation/resume, declared and actual state limits, allocation-size overflow, pixel-visit preflight, failure after partial stack advancement, and callback-exception cleanup.

Validation at this document's initial writing, 2026-12-08:

- Original implementation checkpoint aa0e14c passed strict GCC C++20 standalone compilation.
- Recovered temporal source, pipeline/score private-field guards, and the complete 566-line test source passed strict GCC syntax checking with -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror.
- First integrated hosted compile identified an unused test counter in the earlier partial test file and an MSVC byte-fill narrowing warning. The full resource suite uses the counter; the fill now uses explicit std::uint8_t. These are compiler portability fixes, without relaxed assertions.
- Hosted Release at candidate 185cb297 passed the complete temporal dynamics/resource/failure suite (0.06 seconds); the overall run still required an unrelated historical catalogue-count update. The later ownership-alias guards await the next integrated run.
- Full integrated Release, sanitizer, Windows, artwork, native controls, and owner physical evaluation are tracked by the parent campaign evidence. They must not be inferred from the syntax gate or this document.
