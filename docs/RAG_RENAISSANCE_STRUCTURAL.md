# Renaissance structural and reconstruction faults

Status: FAULT-RENAISSANCE-001, additive operator contracts, **Draft/HOLD** for owner visual evaluation. All seven type versions are `1`. The implementation is `src/core/renaissance_structural.cpp`; the dedicated test is `tests/renaissance_structural_tests.cpp`.

These operators extend the CPU catalogue without changing existing operator types, genome schema, source identity, entropy, project parsing or v1 pixel goldens. Every new descriptor requires topology mutation policy **2**; v1 insertion/substitution ignores it so adding the catalogue does not change historical high-radius descendant addresses. Existing instances expose ordinary typed parameters, support parameter mutation/crossover/locks, and serialize into the established strict genome schema.

No new operator calls a codec, uses floating point, type-puns pixels, uses host endian layout, or reads outside a checked logical image. The transform is an **integer Hadamard transform**, not an implementation or emulation of JPEG's DCT. Decoder-like results are internally defined reconstruction failures rather than malformed files.

## Catalogue and design intent

| Type | Structural effect | Relationship to accepted v1 |
| --- | --- | --- |
| `fault.morton-tiles` | Misreads row-major tile positions as interleaved Morton bit addresses, or the reverse | Adds Morton reconstruction; retains existing linear XOR/mask faults |
| `fault.tile-geometry` | Independently rotates, transposes, shears or folds tile interiors | Does not duplicate the seeded whole-tile permutation |
| `fault.window-alias` | Repeats one source window with optional mirrored tile periods and row drift | Adds repeated bounded windows, preserving ordinary offset semantics |
| `fault.pixel-width` | Consumes logical RGB/RGBA bytes at a wrong per-pixel width | Differs from row-only stride-delta and per-pixel packed-format reinterpretation |
| `fault.fixed-point-lanes` | Interprets pairs of RGB bytes as signed/unsigned 16-bit fixed-point numbers | Explicit pair arithmetic; no native casts or new packed format |
| `fault.hadamard-blocks` | Permutes/drops/quantizes integer transform coefficients and reconstructs blocks | New internal block-transform family |
| `fault.predictive-residual` | Reconstructs pixels with a wrong block predictor and damaged residual | Spatial synthetic prediction; no external codec state |

`register_renaissance_structural(FaultRegistry&)` registers the family. `make_renaissance_structural_operator(type_id, instance_id)` returns useful explicit defaults or `nullopt` for an unknown type. It preserves the supplied stable instance ID and never invents a seed or ID. Defaults are starting recipes, not hidden canonical state: every value is written into ordinary genome parameters.

## Shared spatial mask

Every operator has four required parameters:

| Parameter | Kind / range | Meaning |
| --- | --- | --- |
| `mask_mode` | string | `all`, `none`, `left`, `top`, `checker`, `luma`, `bitplane`, `noise`, `ellipse` |
| `mask_threshold` | u64, 0–255 | Threshold or normalized region extent |
| `mask_scale` | u64, 1–256 | Checker/noise cell size in pixels |
| `mask_invert` | bool | Complements the selected region |

First the operator computes its ordinary result from its immutable input. The mask then restores **all four input channels** at unselected destination pixels. Thus an unselected region remains byte-identical to this operator's input; it does not rewind earlier operators in the stack. Mask computation itself reads the input, never partially written output. This gives an acyclic, comprehensible way to fault a previous mask's visual structure: put an ordinary fault before the masked operator. No hidden image graph, dynamic mask asset or implicit history is introduced.

The modes are exact:

- `all` selects every pixel; `none` selects none.
- `left` selects `x*256 < width*(threshold+1)`; `top` uses `y,height`. Threshold 127 preserves the lower/right half on even-sized images; 255 selects the full extent.
- `checker` selects even `(x/scale + y/scale)` parity.
- `luma` selects `Y >= threshold`, using `Y=(54R+183G+19B+128)>>8`.
- `bitplane` selects nonzero luminance bit `threshold mod 8`.
- `noise` selects when the low byte of the named seed is `<= threshold`. Its address is root seed, stable operator instance ID, purpose `renaissance-spatial-mask-v1`, and words `[x/scale,y/scale,scale]`. This is a specified uniform byte threshold, without shared RNG consumption. Threshold 255 selects all; `none` is the explicit empty selection.
- `ellipse` calculates `nx=((2x+1)*256/width)-256`, similarly `ny`, with unsigned division before signed subtraction, and selects `nx²+ny² <= threshold*256`. It is centered, aspect-normalized and entirely integer.

Inversion is applied last. Unused mask parameters remain explicit in the genome; changing them can change genome identity without changing this particular phenotype. The existing exact-pixel dedupe handles such convergence.

For region genetics, lock every parameter except mask genes to excavate the affected region, or lock mask genes while mutating the fault beneath that region. This is ordinary existing lock/crossover state; it does not claim pixel-identical region preservation across an arbitrary whole stack.

## Morton tile reconstruction

Required parameters in addition to the shared mask:

| Parameter | Kind / range |
| --- | --- |
| `tile_log2` | u64, 1–8 |
| `direction` | `row-as-morton` or `morton-as-row` |
| `address_xor` | u64, 0–65535 |
| `boundary` | `wrap`, `clamp`, `fill` |

The square tile side is `s=2^tile_log2`. For destination local `(lx,ly)`:

- `row-as-morton`: `j=(ly*s+lx) XOR (address_xor & (s²-1))`. Even bits of `j` become source-local X; odd bits become source-local Y.
- `morton-as-row`: interleave local X into even bits and Y into odd bits, XOR with the same masked word, then use `source_x=j mod s`, `source_y=j/s`.

The destination tile origin is added back to the source-local coordinates. Global X/Y are then independently resolved with the established boundary policy. Partial edge tiles do not read invented padding. `fill` emits `(0,0,0,0)` for an absent pixel.

Opposite directions with XOR zero are exact inverses on complete tiles. The 4×4 row-as-Morton red-label fixture is `[0,1,4,5, 2,3,6,7, 8,9,12,13, 10,11,14,15]`.

## Tile geometry

Parameters: `tile_size` u64 1–256; `mode` string; `shear` i64 −256…256; `stagger` bool; `boundary` `wrap|clamp|fill`; shared mask.

Let local coordinates be `(x,y)` and `last=tile_size-1`. Normal source-local maps are:

| Mode | Source-local coordinates |
| --- | --- |
| `rotate90` | `(y,last-x)` |
| `rotate180` | `(last-x,last-y)` |
| `transpose` | `(y,x)` |
| `shear` | `((x+shear*y) mod tile_size,y)`, nonnegative modulo |
| `fold` | `(2*min(x,last-x),2*min(y,last-y))` |

When stagger is true on odd `(tile_x+tile_y)` parity, `rotate90` uses `(last-y,x)`, shear negates its signed amount, and fold reflects both already-folded coordinates around `last`. Stagger does not change the rotate180 or transpose modes. Source tile origins and the global boundary rule are applied last. Shear wraps locally even when the global partial-tile boundary is clamp/fill.

This operator preserves tile positions while changing their interiors; existing `fault.tile-permute` instead moves whole tiles.

## Window aliasing

Parameters: `window_width`, `window_height` u64 1–4096; `origin_x`, `origin_y` i64 −8192…8192; `row_step` i64 −256…256; `mirror_x`, `mirror_y` bool; boundary; shared mask.

The source local coordinate is destination modulo the window dimension. If the appropriate mirror flag is set and that destination tile index is odd, use `window_dimension-1-local`. Endpoints deliberately repeat at mirror boundaries: a two-pixel window gives `0,1,1,0,0,1,…`.

Source X adds `origin_x + (destination_y/window_height)*row_step`; source Y adds `origin_y`. All logical coordinates pass through the explicit global boundary policy. No extra window buffer is allocated. Mirroring here is a specific window mapping, not a change to v1's common wrap/clamp/fill semantics.

## Logical pixel-width disagreement

Parameters: `pixel_bytes` u64 1–8; `channel_phase` i64 −32…32; `source_layout` `rgb|rgba`; `reset_rows` bool; `preserve_alpha` bool; boundary; shared mask.

Define a conceptual source stream with 3 or 4 bytes per source pixel. RGB excludes alpha by logical index; it does not allocate or recode a new source. For destination `(x,y,c)`:

```text
row_origin = y*width*(reset_rows ? source_channels : pixel_bytes)
logical_byte = row_origin + x*pixel_bytes + c + channel_phase
```

Resolve `logical_byte` against the complete conceptual stream with the selected boundary policy. Map a valid conceptual byte back to canonical index `(j/source_channels)*4 + j%source_channels`.

`preserve_alpha=true` computes only RGB and retains original destination alpha. False computes four output channels, even for a virtual RGB source: the fourth output lane intentionally consumes the following RGB byte. Negative/outside fill reads produce zero. Unlike stride-delta, this changes spacing **between adjacent pixels**, as well as optionally propagating that disagreement across rows.

## Fixed-point channel lanes

Parameters: `fraction_bits` u64 0–15; `endian` `little|big`; `signed_word` bool; `gain` i64 −8…8; `bias` i64 −255…255; `overflow` `wrap|clamp`; shared mask.

For each RGB lane, pair it with the next RGB lane cyclically: RG, GB, BR. Assemble `a+256*b` for little endian or `256*a+b` for big endian. Signed interpretation is explicit: values at least 32768 subtract 65536. Compute:

```text
decoded = (interpreted_word * gain) / 2^fraction_bits + bias
```

Signed division truncates toward zero. Then clamp to 0–255 or use nonnegative modulo 256. Alpha remains the original alpha. This models a fixed-point representation mistake, including intentional integer overflow **simulation**, without relying on signed overflow or implementation-defined narrowing.

## Integer block-transform pathology

Parameters: `block_log2` u64 1–4; `mode` string; `coefficient_shift` u64 0–255; `keep_percent` u64 0–100; `quant_step` u64 1–4096; `gain_256` i64 −1024…1024; `preserve_dc` bool; shared mask.

Blocks have side 2,4,8 or 16. Incomplete right/bottom blocks replicate the nearest source edge for the transform only; only actual image pixels are emitted. RGB is centered by subtracting 128 and independently transformed with the separable Sylvester Hadamard matrix in **natural**, not zigzag or frequency-sorted, coefficient order. Alpha is unchanged.

For coefficient destination `i` in flat row-major coefficient space (`count=side²`), choose the input coefficient:

| Mode | Coefficient address |
| --- | --- |
| `retain` | `i` |
| `rotate-ac` | DC stays at zero; others read `1+(i-1+shift) mod (count-1)` |
| `swap-dc` | Exchange zero with `1+shift mod (count-1)` |
| `transpose` | `(i mod side)*side + i/side` |
| `reverse` | `count-1-i` |

A destination coefficient survives when `i*100 < count*keep_percent`. For survivors:

```text
damaged = ((coefficient / quant_step) * quant_step * gain_256) / 256
```

Every signed division truncates toward zero. Dropped coefficients are zero. If `preserve_dc` is true, replace the damaged zero coefficient with the original unmodified zero coefficient **after** the above steps. Apply the same Hadamard transform again, divide each result by `side²` with truncation toward zero, add 128 and clamp to byte range.

Neutral `retain`, 100%, step 1, gain 256 reconstructs RGB exactly, including partially filled edge blocks. The test includes an independent dense parity-basis transform oracle rather than only a second butterfly implementation. Coefficient arithmetic stays below 2²⁶ in magnitude under allowed values.

Work is explicitly limited to **16 Mi padded block pixels**, including edge replication. Excess is an error before output allocation or block execution. Only two 256-element signed-64-bit arrays are needed per channel/block (4096 bytes total); no full-image coefficient buffer exists. This operator has O(pixels × log(block side)) arithmetic and preserves the CPU reference authority.

## Synthetic spatial prediction/residual error

Parameters: `block_size` u64 1–256; `reference_dx`, `reference_dy` i64 −64…64 (in blocks); `residual_gain_256` i64 −512…768; `residual_quant` u64 1–128; `prediction_channel_shift` u64 0–2; boundary; shared mask.

The correct predictor is the RGB value at the destination block's top-left source pixel. Its exact residual is `current_pixel-correct_predictor`. The wrong predictor is the top-left pixel displaced by the explicit reference block vector, under the chosen boundary rule. Its RGB lane is `(destination_channel + prediction_channel_shift) mod 3`.

Quantize the residual with `(residual/q)*q`, multiply by the signed gain and divide by 256, then add the wrong predictor and clamp. Signed division truncates toward zero. Alpha is preserved. Zero gain removes residual entirely; negative gains reverse detail; a channel shift creates prediction/residual chromatic disagreement.

Reference vector zero, channel shift zero, residual quantization one and gain 256 reconstruct exactly. This is a complete internal synthetic coding model, not a claim that a named real codec uses this predictor.

## Qualification and curatorial disposition

The dedicated suite covers analytic coordinate/representation vectors, neutral reconstructions, independent dense Walsh comparison, masks preserving untouched regions, strict roundtrips, disabled no-ops, negative/extreme parameters, all descriptor enum choices, 1×1/narrow/odd dimensions, work ceilings, seven fixed default output hashes, and 896 joint legal-parameter combinations with repeated replay.

The first cloud CPU inspection used a programmatic 384×256 aperture/test-card source, seven default results and seven masked variants. These are implementation inspection, not owner artistic acceptance or Windows native qualification. The observed distinction matters:

| Operator | Proposed disposition | Visual finding and limitation |
| --- | --- | --- |
| Morton tiles | **PROMOTE** | Produces coherent horizontal address fragmentation with recognisable large structure; distinct from existing seeded tile permutation |
| Tile geometry | **PROMOTE** | Quarter-turn blocks dislocate the aperture into radial fragments; masked shear makes purposeful diagonal tears |
| Window alias | **CANDIDATE** | A selected interior window makes strong mirrored anatomy; default top-left window can omit the subject and merely repeat a test strip |
| Pixel width | **CANDIDATE** | Strong representation failure with compressed ghosts and channel-stripe repetition; stripe saturation can dominate combinations |
| Fixed-point lanes | **CANDIDATE** | Preserves global structure but exposes highly coloured low-bit texture; primarily representation/palette range rather than a new spatial effect |
| Hadamard blocks | **PROMOTE** | AC rotation roughens outlines; DC/AC confusion makes regular internal reconstruction stripes with bounded clipping |
| Predictive residual | **PROMOTE** | Wrong-block chroma, missing detail and amplified block residuals give clear codec-like structure without decoder dependence |

Reject the unmodified default top-left window-alias composition as a curated artwork; retain the operator because deliberate window placement demonstrated distinct capability. Likewise, reject aggressively clipped coefficient presets when they flatten all subject structure. The catalogue is not an automatically admitted gallery. Final promotion and artwork selection remain with the principal and owner review.

One illustrative Linux x64 `g++ -O2` pass on this small source measured approximately 1.8–4.7 ms per default operator (including output allocation). Those single-run values only identify obvious hotspots; they are not hardware promises, medians, Windows evidence or acceptance gates. The principal's retained integrated performance evidence supersedes this development observation.

## Compatibility rule

Any change to mappings, masking order, entropy purpose/words, transform ordering, signed division, padding, work ceilings or output bytes after adoption requires a new operator version and explicit compatibility decision. A changed golden is never a substitute for that decision. Existing v1 operator output, canonical JSON/source identities and topology mutation catalogue remain protected separately.
