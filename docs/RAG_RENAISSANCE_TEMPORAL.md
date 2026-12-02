# FAULTMINE Renaissance temporal laboratory

Status: additive research operators, type version 1, Draft/HOLD pending owner visual evaluation. Existing engine/genome/entropy/temporal-frame identity contracts remain version 1. No existing type ID or operator version changes its pixels. New type IDs fail clearly on older engines.

## State, authority and budgets

All five operators execute in the authoritative CPU pipeline using exact integer arithmetic. The same explicit semantic frame supplies GUI rendering, CLI rendering and batch mining. Presentation FPS remains non-semantic. Every request starts from frame zero; request order cannot carry hidden state into another render.

`OperatorTemporalState::previous_output` is the unchanged v1 payload. The additive `history` payload is an ordered array of immutable owned frames, newest first. Shared ownership avoids recopying every older frame on each tick; it never aliases a mutable working image. Histories are private to one operator instance. They are reconstructible from source/genome/frame, so no additional project fields or hidden files are needed.

The registry supplies a pure history estimator for each new operator. Before replay, the pipeline rejects a declared history budget above **8 frames / 64 MiB per operator** or **256 MiB across the mixed stack's retained temporal images**. This accommodates eight full-HD RGBA8 frames in one history. When a new operator is enabled, preflight conservatively reserves one image for each enabled legacy temporal executor as well, so existing feedback cannot escape the combined ceiling. A legacy signal-only executor may actually retain no image; that conservative reserve is documented rather than guessed from its type name. Legacy-only stacks are unaffected. Validation also checks returned state extents, count and bytes at each tick. At a tick transition one new immutable image is allocated before the evicted frame is released; current input/output buffers and optional lattice storage are additional to the retained-history budget.

Any enabled Renaissance temporal operator opts the request into a maximum **4096 replay ticks** (`frame_index <= 4095`) and **512 Mi pixel-operator visits**: `width * height * enabled_operator_count * (frame_index + 1)`. The work check uses division and short-circuiting before multiplication or frame increment could overflow. It rejects a request explicitly rather than rendering a proxy or truncating replay. Disabled new operators do not change a legacy request's acceptance. Legacy-only genomes retain their existing resource and output contract.

Every new descriptor requires topology mutation policy 2 for insertion/substitution. Adding this catalogue therefore does not change the operator-choice pool of historical policy-1 high-radius mutation.

## Streamed sequence execution

`render_pipeline_sequence(source, genome, registry, begin, end, callback)` performs the same replay only once through `[0,end)`, delivering immutable canonical images for `[begin,end)` in semantic order. Warmup frames before begin advance state without being delivered. The callback consumes each image before the next tick; no complete sequence array is retained. Returning false cancels after the delivered frame, with explicit delivered count and cancellation status. An empty/reversed range, missing callback, or end above4096 fails before execution. The new sequence API applies the same256MiB retained-state and512Mi pixel-operator-work ceilings even to legacy-only stacks, with at least one work unit per source copy for an empty stack. The historical random-access API retains its legacy-only acceptance.

This additive API removes repeated prefix work when building authored galleries or temporal exports: N sequential frames require N replay ticks instead of N(N+1)/2. Existing random-access rendering retains its original definition and entry point. Tests compare every streamed frame of a multi-history stack to an independently replayed frame, including a nonzero start and cancellation. There is no process-global playback cache.

## Channel time

Type: `temporal.channel-time`.

Parameters `r_delay`, `g_delay`, `b_delay`, `a_delay` are unsigned semantic delays in `0..8`. The operator retains its **input**, not its output. Each channel samples its own delay at the same spatial pixel. Delay zero reads current input; during startup, an unavailable older delay clamps to the earliest available input (frame zero). Frame zero is exact passthrough.

Future-frame reads are deliberately excluded: they would require defining upstream graph lookahead and interactions with feedback. Past-time separation is explicit and composable. Place a moving raster or field operator before channel-time to produce colour separation from a still source. A completely static upstream image has no temporal colour separation; this is correct, not a hidden animation.

Default: R/A current, G two ticks old, B five ticks old. Alpha is independently delayed only when its explicit parameter requests it.

## History combination

Type: `temporal.history-combine`.

- `taps`: 1..8, including current input;
- `mode`: `min`, `max`, `median`, `xor`, `bitplanes`;
- `channels`: `r`, `g`, `b`, `a`, `rgb`, `rgba`;
- `mix_256`: 0..256.

The operator retains up to `taps-1` **input** frames. During startup only available frames participate; no artificial zero or duplicated frames enter the reducer. Reduction is per selected byte. Median uses the lower middle value for an even tap count. XOR combines all available selected bytes. Bitplane mode assigns bit `b` from chronological lag `b % available_taps`, with lag zero the current input. These are exact byte operations, not float temporal filters.

The reduced byte blends with current using `(current*(256-mix) + reduced*mix + 128)/256`. Unselected channels pass through unchanged. Default bitplane mode with five taps produces delayed bit strata without the rapidly saturating appearance of repeated maxima. `max`/`min` are useful technical controls; their aesthetic value is source-dependent.

## Synthetic block prediction

Type: `temporal.codec-prediction`.

This is an internal synthetic codec model. It neither encodes malformed files nor invokes an external decoder.

| Parameter | Range / meaning |
| --- | --- |
| `block_size` | 1..128 pixels; square blocks clipped to actual image edges |
| `delay` | 1..8 previous operator-output ticks |
| `vector_radius` | 0..64 pixels on each axis |
| `refresh_period` | 1..256 ticks; frame 0 and multiples refresh from current input |
| `failure_256` | 0..256; block-selection probability numerator |
| `residual_256` | 0..512; residual gain with denominator 256 |
| `quantizer` | 1..128, integer residual step |
| `mode` | `residual`, `hold`, `luma-only` |
| `boundary` | standard `wrap`, `clamp`, `fill` |

For each block at frame N, a named stream uses purpose `renaissance-codec-block-v1` and words `[block_x, block_y, N]`. The first unbiased draw below256 selects whether the block fails; subsequent draws independently select signed X/Y displacement in the declared radius. Non-selected blocks pass through. Selected blocks predict from the delayed **output** image at the displaced coordinates, allowing recursively corrupted old blocks to survive.

Residual is current input minus the *co-located* delayed reference. Quantization is `(delta / quantizer) * quantizer`, with signed division truncating toward zero. The emitted RGB byte is `clamp(wrong_prediction + quantized_delta*residual_256/256, 0, 255)`. `hold` drops residual entirely. `luma-only` computes the residual from exact `(54R+183G+19B+128)/256` luminance and applies it to the predicted RGB, retaining incorrect chroma. Alpha remains current input.

This definition gives a useful independent invariant: zero motion, quantizer1 and residual gain256 reconstruct current input exactly in `residual` mode, even after many frames. The tests prove it. Periodic keyframes deliberately reset accumulated corruption and are part of the genome, not playback scheduling.

## Raster and field collapse

Type: `temporal.raster-sync`.

Parameters: `period_frames` 1..256, `hsync_pixels` 0..4096, signed `line_pitch_delta` -4096..4096, signed `roll_pixels` -256..256, signed `field_offset` -4096..4096, `field_mode` (`progressive`, `weave`, `bob`), and standard boundary policy.

Each row obtains horizontal sync displacement from the existing exact triangle modulator with row-addressed phase `y % period`. Vertical displacement is `roll_pixels * (N % height)` resolved against height. `bob` reads row `2*floor(y/2) + (N%2)` before vertical displacement. `weave` reads the previous **input** on the inactive field parity; active rows use current input. Missing initial history reads current input. Other modes retain no history.

After selecting a row, logical linear pixel address is:

`resolved_y * (width + line_pitch_delta) + x - hsync_displacement - odd_row_field_offset`.

That address resolves against the entire bounded pixel array. Consequently wrong line length can cross row boundaries intentionally. This is a real pitch disagreement, not merely a cosmetic horizontal shift. Fill emits transparent zero RGBA; wrap/clamp follow the accepted logical-address contract. Negative pitch is a safe simulation over checked extents.

## Motion lattice and recursive field memory

Type: `temporal.motion-lattice`.

Parameters: `cell_size` 4..256, `amplitude_pixels` 0..128, `period_frames` 1..256, `history_delay` 0..8, `mix_256` 0..256, `decay_256` 0..256, boundary policy.

A bounded lattice covers the image plus one outer cell. At each node, purpose `renaissance-motion-lattice-v1` with words `[node_x,node_y,time_bucket]` draws two integer vector components in the declared signed amplitude range. Adjacent time-bucket vectors interpolate with exact integer division; the four spatial nodes interpolate bilinearly, also with signed division toward zero. A maximum1048576 nodes limits auxiliary storage to16MiB.

Delay zero samples the current input through this synthetic vector field. A positive delay samples previous **operator output**, creating a constrained recursive field, with startup clamped to the earliest retained output. The sampled RGB byte decays by `(byte*decay_256+128)/256`, then mixes with current RGB using the same exact denominator256 blend. Alpha stays current. This is generated motion, not analyzed optical flow.

Only the operator's own finite history forms a feedback edge. No arbitrary graph, cross-instance hidden buffer or unrestricted cyclic program is introduced.

## Qualification and use

`renaissance_temporal_contracts` includes exact channel-time startup vectors, independent min/max/median/XOR/bitplane arithmetic, lossless prediction reconstruction, stale hold/keyframe reset, full typed genome roundtrip, nonchronological replay, frozen output hashes, disabled bypass, mutation-pool metadata, tiny/odd/partial-block images under every boundary, invalid/extreme parameters, and preflight history/work limits.

Existing temporal tests remain required and must keep every accepted vector. Native Windows Debug/Release execution is a separate integration gate. Local host tests and canonical CPU images do not constitute physical Win32 playback, owner visual admission or a real-time performance promise.
