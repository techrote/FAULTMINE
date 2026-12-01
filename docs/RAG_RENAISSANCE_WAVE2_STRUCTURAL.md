# Wave2 structural reconstruction laboratory

Status: additive FAULTMINE research, **Draft/HOLD**. These four CPU operator contracts are new type IDs at version 1. Existing v1/Renaissance-1 operator meanings, defaults, source identities, genomes, macros and foundry outputs are unchanged. Implementation: `src/core/renaissance_wave2_structural.cpp`; qualification: `tests/renaissance_wave2_structural_tests.cpp`.

| Type | Distinct reconstruction failure | Neutral configuration |
| --- | --- | --- |
| `fault.wavelet-bands` | Routes and damages multiscale reversible 5/3 wavelet detail planes | Identity routing, zero phases, quantization 1, gain 256 |
| `fault.scan-predictor` | Encodes RGB residuals with one scan predictor and reconstructs with another | Matching predictors, decoder byte distance 3, XOR 0 |
| `fault.chroma-reconstruction` | Subsamples, shifts and misidentifies reversible YCoCg-R planes | 1×1 chroma blocks, zero shifts, normal order, quantization 1, gain 256 |
| `fault.contour-advection` | Walks a bounded address field derived from the current input's contours | Step displacement 0 |

The wavelet operates across multiple image scales rather than repeating the existing block Hadamard transform. Scan prediction is an acyclic residual reconstruction process rather than the existing wrong block anchor or external decoder pathology. Chroma reconstruction explicitly separates signed chroma from reversible luma rather than shifting RGB channels. Contour advection derives its vector field from stage-input pixels rather than the existing temporal vector lattice.

## Registration, identity and containment

`register_renaissance_wave2_structural(FaultRegistry&)` registers the four types. `make_renaissance_wave2_structural_operator(type_id, instance_id)` supplies complete explicit defaults, preserves the supplied instance ID and returns `nullopt` for an unknown type. Defaults are serialized ordinary parameters, with no hidden preset state or new genome primitive.

Every descriptor sets `minimum_topology_mutation_policy=2`, so historical v1 topology mutation retains its previous catalogue. The operators remain available for explicit stack editing, typed parameter mutation, locks and crossover. Integration adds their source to the core build and calls registration/default factories; it does not append them to the frozen R1 macro list or foundry recipe.

The four operators use integers, checked logical coordinates and bounded buffers. None invokes a codec, parses a malformed image, casts bytes to native numeric objects, uses floating point, or introduces persistent/hidden temporal state. A changed upstream frame may change the current input and therefore the result; these operators do not independently inspect a frame clock.

Each enabled operator rejects input larger than **4 Mi pixels** before allocating output or scratch. The error asks for a smaller source or an explicitly noncanonical proxy; no silent reduction occurs. Disabled operators retain the ordinary pipeline bypass meaning. Source validation and its independent 512 MiB core ceiling still apply.

## Shared masks

All four operators reuse the exact spatial-mask-v1 meaning documented in [RAG_RENAISSANCE_STRUCTURAL.md](RAG_RENAISSANCE_STRUCTURAL.md): required `mask_mode`, `mask_threshold` 0–255, `mask_scale` 1–256 and `mask_invert`.

The modes are `all`, `none`, `left`, `top`, `checker`, `luma`, `bitplane`, `noise` and `ellipse`. Noise retains the named entropy purpose `renaissance-spatial-mask-v1` and identity words `[x/scale,y/scale,scale]`. All predicates inspect the immutable operator input. After the full reconstruction, unselected destination pixels recover all four input channels. Masking is an output-region constraint; it does not cut predictor dependencies or change how a selected sample can read an unselected input region.

## Reversible wavelet subband pathology

| Parameter | Kind / allowed values |
| --- | --- |
| `levels` | u64, 1–6 |
| `routing` | `identity`, `cycle`, `coarse` |
| `bands` | `all`, `horizontal`, `vertical`, `diagonal` |
| `active_levels` | `all`, `finest`, `coarsest` |
| `phase_x`, `phase_y` | i64, −64…64, within the selected coefficient source plane |
| `quant_step` | u64, 1–1024 |
| `gain_256` | i64, −1024…1024 |

RGB channels independently subtract 128 and use reversible integer 5/3 lifting. Alpha is retained. The transform defines its own precise ordering and edge extension; it does not claim byte compatibility with a compressed file format.

For a one-dimensional row or column, separate original even samples `e[i]` and odd samples `o[i]`. Let `low_count=ceil(length/2)`, `high_count=floor(length/2)`. A missing adjacent even/detail sample repeats the nearest available sample of that same parity. If there is no odd sample, the line is unchanged. Forward lifting is:

```text
d[i] = o[i] - floor((e[i] + e[i+1]) / 2)
s[i] = e[i] + floor((d[i-1] + d[i] + 2) / 4)
```

Store all `s` samples before all `d` samples. Every floor is mathematical floor, including negative odd values; no signed right shift defines the result. Inversion subtracts the update from `s` to reconstruct all even samples, then adds the prediction to `d` to reconstruct all odd samples.

At each level, transform rows first, columns second, within the active upper-left rectangle. Recurse into its low/low rectangle, using ceiling halves, until the requested level count or a 1×1 rectangle. Thus odd dimensions and 1×N/N×1 sources have explicit meanings. Inversion visits levels from coarse to fine and reverses the axes: columns, then rows.

The detail rectangles are:

- **horizontal:** highpass X / lowpass Y, upper right;
- **vertical:** lowpass X / highpass Y, lower left;
- **diagonal:** highpass X / highpass Y, lower right.

The low/low coefficients are never directly damaged. `active_levels` selects the actual finest or coarsest available level, not an unavailable requested level. `bands` filters destination detail rectangles.

All routing reads an immutable copy of the completed forward transform. `identity` reads the same detail plane. `cycle` reads the next nonempty plane in horizontal → vertical → diagonal → horizontal order; singleton dimensions skip empty planes. `coarse` reads the final coarsest low/low rectangle. For a destination coordinate `(x,y)` in a detail rectangle of size `(dw,dh)`, mapped source coordinates are `floor(x*sw/dw), floor(y*sh/dh)`. Add the signed phases, wrap within that source rectangle, and read its coefficient. No implied padded coefficient exists.

The destination coefficient becomes:

```text
((coefficient / quant_step) * quant_step * gain_256) / 256
```

Those divisions truncate toward zero. After inverse lifting, add 128 and clamp RGB to 0–255. This distinction between floor in lifting and truncation in damage is canonical.

The independent odd vector `[5,10,25,80,90]` has lowpass `[3,30,102]` and detail `[-5,23]`. Removing detail reconstructs `[3,16,30,66,102]`. For the centered 2×2 input `[10,30;50,90]`, transformed coefficients are `[−83,30;50,20]`; cycling the three detail planes reconstructs `[17,52;22,87]`.

Forward intermediates are bounded by `128*2^12`. Maximum damage gain is four. A conservative inverse-axis recurrence `M_next <= 3*M+2` over twelve axes remains below `2^41`; signed 64-bit arithmetic has ample headroom. Scratch consists of two signed-64-bit image planes and one line buffer of `max(width,height)` elements, reused across RGB. Including borrowed input and output, the conservative maximum is 128 MiB at the pixel ceiling, before surrounding pipeline/session storage.

## Scan predictor disagreement

| Parameter | Kind / allowed values |
| --- | --- |
| `encode_filter`, `decode_filter` | `none`, `sub`, `up`, `average`, `paeth` |
| `decode_bpp` | u64, 1–8, logical RGB-byte distance |
| `residual_xor` | u64, 0–255 |
| `restart_rows` | u64, 0–256; zero means no periodic restart |
| `scan_order` | `forward`, `serpentine` |

Treat each row as logical RGB bytes; source alpha is excluded and retained unchanged. Forward scan visits pixels left to right, and RGB lanes in that order. Serpentine scan reverses pixel order on odd rows but retains RGB lane order. The encoder's left distance is exactly three logical bytes. The decoder uses `decode_bpp`, intentionally allowing reconstruction dependencies to cross colour lanes.

For left, upper and upper-left values `a,b,c`, predictors are:

| Filter | Predictor |
| --- | --- |
| `none` | 0 |
| `sub` | `a` |
| `up` | `b` |
| `average` | `floor((a+b)/2)` |
| `paeth` | Among `a,b,c`, choose the value closest to `a+b-c`, breaking ties in that order |

Left values before the current row's scan start are zero. Upper values refer to the same physical source coordinate, even when the previous row scanned in the opposite direction. Upper-left uses the current row's scan direction and the appropriate byte distance. Upper/upper-left are zero on row zero and on every row divisible by nonzero `restart_rows`.

The encoder reads only the immutable input. Compute its residual modulo 256 and XOR with `residual_xor`. The decoder adds its predictor modulo 256, using already reconstructed bytes from the current or previous row. Writes follow a finite row/byte order, so all dependencies are available and acyclic. No history beyond this single output image or unrestricted feedback graph exists.

Matching predictors, byte distance three and XOR zero exactly reconstruct every channel for both scan orders and all restart periods. `none` decoding exposes residuals directly. For a Sub-encoded grey row `[10,30,25]`, that gives `[10,20,251]`; the final value is explicitly modular negative residual, not signed overflow. Predictor values and sums fit small signed integers; the implementation performs all modular narrowing deliberately. It allocates only the ordinary output image.

## Luma/chroma reconstruction disagreement

| Parameter | Kind / allowed values |
| --- | --- |
| `block_width`, `block_height` | u64, 1–32 |
| `co_dx`, `co_dy`, `cg_dx`, `cg_dy` | i64, −256…256, source-plane displacement in pixels |
| `plane_order` | `normal`, `swap`, `co-as-y`, `cg-as-y` |
| `chroma_quant` | u64, 1–256 |
| `chroma_gain_256` | i64, −1024…1024 |
| `reconstruction` | `nearest`, `linear` |
| `boundary` | `wrap`, `clamp`, `fill` |

The reversible YCoCg-R lifting is:

```text
Co = R - B
t  = B + floor(Co/2)
Cg = G - t
Y  = t + floor(Cg/2)
```

`Y` remains in 0–255; Co and Cg are signed, in −255…255. Divide the source into explicit chroma blocks. Average Co/Cg over actual pixels, including partial edge blocks, with truncation toward zero. No padded samples contribute to the average. Retain destination-pixel Y and alpha.

Each signed chroma plane has independent pixel displacements. Positive offsets read farther right/down. Nearest reconstruction floors the displaced pixel coordinates by block width/height. Linear reconstruction treats averages as samples at block centers. For either axis with block size `b` and displaced pixel coordinate `x`, compute:

```text
q = floor((2*x + 1 - b)*256 / (2*b))
i = floor(q/256)
f = q - i*256
```

Use the four neighboring grid samples with integer bilinear weights and divide their signed weighted sum by 65536, truncating toward zero. The lattice remains regular at partial edge blocks. Resolve grid coordinates independently with the selected boundary policy. Missing `fill` samples are **zero chroma**, not absent full RGBA pixels; normal plane order therefore retains luma with neutral colour.

Quantize and scale each reconstructed chroma value as `(value/q)*q*gain/256`, truncating toward zero. `normal` retains plane order; `swap` exchanges Co and Cg; `co-as-y` exchanges reconstructed Co with original destination Y; `cg-as-y` does the analogous exchange with Cg. Those exchanges happen after chroma quantization/gain. Inverse lifting is:

```text
t = Y - floor(Cg/2)
G = Cg + t
B = t - floor(Co/2)
R = B + Co
```

Clamp the final RGB lanes. Retain alpha exactly. Grid entries use explicit signed integers; no native packed representation, floating point or chroma format decoder participates. The largest block has 1024 samples; all sum, interpolation and gain intermediates are bounded. The two signed-32-bit grid lanes need at most 32 MiB at the pixel ceiling, in addition to input/output.

## Source-derived contour advection

| Parameter | Kind / allowed values |
| --- | --- |
| `field_scale` | u64, 1–64, lattice cell size |
| `steps` | u64, 1–16 |
| `step_pixels` | i64, −128…128, maximum displacement per step |
| `mode` | `normal`, `tangent`, `saddle` |
| `threshold` | u64, 0–255 |
| `field_channel` | `luma`, `red`, `green`, `blue` |
| `boundary` | `wrap`, `clamp`, `fill` |

“Source-derived” means this operator's immutable stage input, including earlier faults in the stack. Luma uses `(54R+183G+19B+128)/256`. At each lattice cell center `(cell*scale + scale/2)`, clamped to the last actual pixel, compute the standard integer 3×3 Sobel horizontal/vertical convolution. Neighbor scalar samples use the explicit boundary policy; fill contributes scalar zero. Each gradient component is in −1020…1020 and is retained in a signed-16-bit field.

Each destination starts at its own Q8 coordinate `(256*x,256*y)`. For every bounded step, floor the logical coordinates to pixels, resolve them with the boundary rule, and read the field cell containing that sample. Stop when the sample is absent or `max(abs(gx),abs(gy)) < 4*threshold`. Choose the vector:

| Mode | Vector |
| --- | --- |
| `normal` | `(gx,gy)` |
| `tangent` | `(−gy,gx)` |
| `saddle` | `(gx,−gy)` |

Add `(vector_component*step_pixels*256)/1020`, truncating toward zero. The logical Q8 position itself is not clamped or wrapped; boundary resolution applies to each field lookup and the final sample. After the last step, floor, resolve, and copy the complete sampled RGBA pixel, or emit `(0,0,0,0)` for fill. Fractional positions use explicitly defined nearest/floor reconstruction, not hidden interpolation.

The maximum walk is 2048 pixels per axis over sixteen steps. A flat periodic input has zero gradient and no hidden motion. At the 4 Mi-pixel ceiling there are at most 64 Mi address-walk visits, plus construction of the bounded field. The field occupies at most 16 MiB, additional to input/output.

## Qualification and curation status

The dedicated suite includes 507 exact neutral 5/3 inverses on odd/singleton/narrow dimensions, hand-derived one/two-level coefficient vectors, a separate two-pass scan-predictor oracle across 400 parameter combinations, a 4096-colour YCoCg-R cube, analytic signed chroma averages and Q8 interpolation, 144 comparisons with an on-demand chroma oracle, 216 comparisons with an uncached dense Sobel-advection oracle, 144 comparisons with a per-pixel noise-mask oracle, full-RGBA mask preservation, strict schema roundtrips, future-version rejection, every enum option, extreme/missing/wrong-kind parameters, 512 joint legal parameter combinations and a preallocation work-ceiling check.

GCC `-O2` qualification passes with `-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror`. AddressSanitizer and UndefinedBehaviorSanitizer also pass the executor/oracle/default-golden suite with standard-library assertions enabled. Leak detection is disabled because the cloud execution environment does not support that check; this is not leak-coverage evidence. The principal's integrated/native qualification supersedes local development checks.

### Frozen default recipes

The default suite uses the 17×13 RGBA fixture defined in the test, including zero/partial alpha, root seed `0123456789abcdef` and instance ID `0000000012345678000000009abcdef0`. Source identity is `a43cd6551fe32ac18a6fa2de4619f516df788a7df89d1122103693afd4465990`. Both complete canonical genome identities and pixel identities are frozen in the test; the four pixel identities are:

| Operator | Canonical output identity |
| --- | --- |
| Wavelet bands | `7fe0f9eb793cc13030ab769357ddbc8dd80e074429c5af3c6d9798d688096ef0` |
| Scan predictor | `ad5e7c1c70846ebe31c6bdcbf5b77f946958650cd57c3027471cb8e6f4403f57` |
| Chroma reconstruction | `cf2b203ca3e5df6727a2b4a8520fd11e418eae04d24a4ed7e0e6c28858440126` |
| Contour advection | `3eeaeb8a6d50708c10fdafa45f9e06ba545e4ae157a9e24e11bbcb627749e492` |

### Actual visual inspection

Development rendered and inspected four 384×256 internally generated sources (`relay-garden`, `glyph-grid`, `contour-field`, `test-chart`) with the four defaults, four alternative recipes and three combinations. A subsequent bounded 72-image sweep examined stronger contour/predictor settings on two sources, followed by twelve masked/composite specimens. These are candidate renders, not automatic artistic admission. Each retained candidate has an explicit genome, source recipe/binding, normalized pixel identity, frame-zero identity and render receipt.

| Family / recipe | Proposed disposition | Observed reason |
| --- | --- | --- |
| Wavelet bands | **PROMOTE** | Multiscale feathering, warped halos and repeated lowpass reconstruction create territory distinct from block Hadamard faults. The default and coarse-to-detail recipes remain recognisable while changing reconstruction structure. |
| Scan predictor | **PROMOTE** | Sparse vertical residual ghosts, horizontal propagation and channel-distance disagreement expose coherent synthetic scan/decoder failure. Matching predictors still provide a tested exact inverse. |
| Chroma reconstruction | **PROMOTE** as a composable representation fault | Reversible luma with independently displaced signed chroma gives controlled edge colour, subsampling and plane confusion; wavelet-plus-chroma is particularly useful. It is less structurally dramatic alone. |
| Contour advection | **PROMOTE** with explicit coarse presets; gentle default retained | Fine fields mostly abrade edges. Scales 8–16, twelve steps and displacement ±96 produce source-following fractures and bends. Geometric masks preserve unselected regions exactly. |
| Predictor with XOR 13, Up encoding and Paeth reconstruction at byte distance 4 | **REJECT composition** | Dense colour texture overwhelms source structure on the inspected sources. The underlying bounded mechanism remains useful at other settings. |
| Co-as-luma, gain 384 | **REJECT as a default composition** | Mostly dark red reconstruction on the inspected sources; insufficient range for a primary owner-review preset. |
| Fine contour fields with large steps | **CANDIDATE composition** | Often erase isolated edges or turn them into stipple. Coarse fields are the stronger structural demonstration. |
| Lowpass wavelet followed by normal/saddle advection | **CANDIDATE composition** | Produces melted cellular/patch forms on the geometric source, but washes out the contour-ramp source. Curate per source rather than applying it universally. |

No new smoothing parameter was necessary to demonstrate larger contour bends. Useful explicit recipes, on top of factory defaults, are:

- **Contour fracture:** `field_scale=16`, `steps=12`, `step_pixels=96`, `mode=normal`, `threshold=0`. For a selected center, set `mask_mode=ellipse`, `mask_threshold=180`.
- **Contour saddle:** `field_scale=8`, `steps=12`, `step_pixels=96`, `mode=saddle`, `threshold=0`. `mask_mode=checker`, `mask_scale=32` provides alternating preserved regions.
- **Lowpass flow:** first use wavelet `levels=3`, `routing=identity`, `phase_x=0`, `quant_step=1`, `gain_256=0`; then contour `field_scale=2`, `steps=12`, `step_pixels=96`, `mode=normal`, `threshold=0`. Mask both operators identically when preserving an untouched outer region.

### Measured optimization

Initial chroma linear reconstruction redundantly resolved the same row and corner coordinates for each sample. Hoisting row coordinates and resolving each axis once reduced the measured 384×256 default from roughly 12.9–13.5 ms to 3.8–4.0 ms across the four sources (GCC `-O2`, median of three repeats). All **48 before/after canonical BMPs and their genome/source/pixel identities remained byte-identical**. The independent on-demand chroma oracle additionally covers signed shifts, all plane orders, both reconstruction methods and all boundary policies.

Noise masks initially recalculated the same named entropy address for every pixel in a mask cell. Cells larger than one pixel now evaluate that address once and restore unselected contiguous RGBA row spans. No extra scratch or new parameter is needed. On a seeded noise source with default chroma reconstruction and a 16-pixel mask cell, median render time fell from 70.4 to 40.3 ms at 1280×720 and from 327.2 to 183.8 ms at 2048×2048. The six measured unmasked/pixel-mask/cell-mask before-and-after cases retained identical source, genome and output identities; the separate 144-case per-pixel oracle covers odd edges, scales 1 through 256, threshold endpoints and inversion.

These development timings identify an actual hotspot; they are not Windows acceptance, portable performance promises or regression thresholds. Scratch bounds and canonical semantics are unchanged by the optimization. Physical owner evaluation and final composition selection remain separate gates.

### Bounded high-resolution cost

A separate GCC `-O2` run measured the actual canonical CPU renderer on generated `noise` with seed `f001cafe12345678`. Each case rendered three times and required exact repeated bytes. Timing excludes generation, normalized hashing and file encoding. The cases used complete explicit ordinary genomes and retained their source/genome/output identities in the development receipt.

| Recipe | 1280×720 median | 2048×2048 median, exactly the 4 Mi-pixel ceiling |
| --- | ---: | ---: |
| Default wavelet bands | 123.9 ms | 860.4 ms |
| Default scan predictor | 35.6 ms | 179.6 ms |
| Default chroma reconstruction | 36.7 ms | 190.6 ms |
| Default contour advection | 161.6 ms | 819.7 ms |
| Wavelet: six levels, coarse routing, gain −1024 | 105.2 ms | 824.8 ms |
| Contour: scale 1, sixteen steps, step 128, threshold 0, normal mode | 505.4 ms | 2462.5 ms |

The last contour case explicitly performs sixteen field visits per pixel and represents the declared 64 Mi-visit work ceiling. It is a bounded expensive canonical render, not a real-time promise. Across this isolated benchmark process, Linux reported 132880 KiB maximum resident memory, including the source, a retained previous output for repeat comparison, transient pipeline buffers and hashing. That is observed process memory for these cases, not a universal application RSS ceiling. The existing labeled proxy path remains the way to preview larger compositions interactively; these measurements never authorize silently substituting proxy pixels for canonical output.

Any later change to lifting rounding, band layout, route ordering, predictor ties, scan/restart order, chroma coordinates, field sampling, mask semantics, work ceilings or output bytes requires an explicit operator-version decision after adoption. No R1 golden is updated to accommodate a Wave2 change.
