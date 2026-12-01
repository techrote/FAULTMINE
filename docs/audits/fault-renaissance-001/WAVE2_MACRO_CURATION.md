# Wave2 macro curation — FAULT-RENAISSANCE-001

Status: **Draft/HOLD for owner visual evaluation.** These dispositions describe developer review of actual canonical CPU renders. They do not automatically admit artwork and are not aesthetic scores.

## Evidence and reproducibility

The pre-curation first comparison rendered 108 identified frames: 12 explicit recipes × three generated sources × semantic frames 0, 7 and 15. The focused contour comparison expanded that finite product to 144 frames with four more compositions. A separate chroma study added 16 frames: four parameter variants × two sources × frames 0 and 15. The 108 original frames were retained unchanged in the 144-frame study and checked against their original receipts before duplicate raw files were removed.

The sources are `relay-garden`, `glyph-grid` and `contour-field`, each 384×256 with seed `f001cafe12345678`. Every manifest embeds the generated-source recipe, normalized source identity, complete ordinary genome, canonical genome identity, output pixel identity and semantic frame identity. Macro names are labels for the recorded expansion; the recorded genome is reconstruction authority if a later research default changes. Source generation, BMP V4 decoding, canonical genome serialization and frame identities were checked independently in Python. The C++ gallery additionally checks ordinary genome roundtrip, default-macro random access against streamed history, and exact original RGBA preservation outside composed ellipse/checker masks.

- `wave2-macros-initial/macro-review.json`: the 108-frame first comparison; SHA-256 `03441d3f8797994441574267a9ef9fefa1e6cb3a073ea2cfc1a69a43b5f9c2ea`.
- `wave2-macros-focused/macro-review.json`: the 144-frame contour comparison; SHA-256 `67be337f317dd08448b7de1cc893344438faad5dfb4623ebc5ba1957e48e144a`.
- `wave2-macros-focused/chroma-study.json`: the 16-frame targeted chroma comparison; SHA-256 `e2cf9833461833e4614b848940159c06abca2bd53297f8539976356c5f27e275`.

The seven focused contact sheets are presentation compositions of the individually identified CPU frames. They contain no generated-model imagery, image enhancement or aesthetic selection algorithm. Individual images were alpha-composited over the stated presentation background; their pixel hashes refer to the underlying canonical RGBA output, not the contact sheet. Raw rejected candidate BMPs need not be retained because source recipes, full genomes and exact frame identities remain available.

## Curated result

The final four-macro set has now been rendered again: **36 canonical frames**, three sources and frames 0, 7 and 15, with all 80 raw gallery files independently verified. See `wave2-macros-curated/` for three compact contact sheets, complete recipes and receipt identities. The final manifest SHA-256 is `32a58f46f827b43956f908c2519fa3c09bdf14c865d17b1eb48b5d6d311f3075`. Every overlapping contour/chroma receipt matches its previously reviewed recommended variant, and the unchanged wavelet/predictor receipts remain exact.

## Recommended default changes

**Contour river:** replace the first coarse-coefficient composition with the reviewed `contour-fracture` recipe. Keep the explicit order `fault.contour-advection` → `fault.wavelet-bands`.

| Operator | Parameters |
| --- | --- |
| Contour advection | `field_scale=16`, `steps=12`, `step_pixels=96`, `mode=normal`, `threshold=0`, `field_channel=luma`, `boundary=wrap` |
| Wavelet bands | `levels=3`, `routing=identity`, `bands=all`, `active_levels=all`, `phase_x=0`, `phase_y=0`, `quant_step=1`, `gain_256=128` |
| Both masks | `mask_mode=all`; other explicit factory mask defaults retained |

On the curved colour field this bends and fractures the existing contour bands over larger distances. On the relay and glyph sources it produces local breaks and doubled edges while preserving the broad layout. The initial coarse-wavelet reconstruction imposed a fine grid on every source and obscured the advection. The recommended composition removes that dominant grid without adding a new operator or changing any operator meaning.

**Chroma rift:** increase only the motion-lattice `amplitude_pixels` from 10 to **24**. Keep the existing chroma reconstruction and channel delays. This is the exact `chroma-motion-wide` recipe in the focused chroma manifest.

| Operator | Parameters retained or selected |
| --- | --- |
| Motion lattice | `amplitude_pixels=24`; existing `cell_size=24`, `history_delay=0`, `period_frames=12`, `mix_256=224`, `decay_256=248`, `boundary=wrap` |
| Chroma reconstruction | `block_width=8`, `block_height=2`, Co offset `(12,0)`, Cg offset `(-7,3)`, `plane_order=swap`, `chroma_quant=4`, `chroma_gain_256=320`, `reconstruction=linear`, `boundary=wrap` |
| Channel time | R delay 0, G delay 3, B delay 7, alpha delay 0 |

At frame 0 the retained chroma parameters preserve the saturated purple/green contrast of the initial macro. At frame 15, the broader motion field and delayed channels form larger coloured contours and curls. Increasing the chroma offsets and switching to normal plane order was compelling later in time but made the initial relay image substantially greyer. Amplitude 20 is a useful milder local-excavation neighbour; amplitude 24 was the stronger two-source demonstration. All three amplitude-only candidates retain the same operator topology and instance identities.

## Disposition of the explored compositions

| Composition | Disposition | Visual reasoning |
| --- | --- | --- |
| Wavelet tide | **PROMOTE** | Distinct multiscale ringing and coloured reconstruction errors while source geometry remains legible. |
| Wavelet coarse tide | **CANDIDATE** | Useful regular lattice/rivet texture; less varied than the main tide and can dominate a simple source. |
| Predictor bloom | **CANDIDATE** | Distinct residual stripes and colour leakage, but very sparse on some geometric sources. Keep available for composition and owner review. The valid chroma plane token is `normal`. |
| Predictor Sub→Up | **CANDIDATE** | A useful directional variant, but similar enough to the default that it does not merit a separate macro. |
| Predictor cross-lanes | **LAB** | Grey horizontal interference is distinct but often suppresses source colour and large-scale structure. |
| Predictor noise control | **REJECT composition** | Dense Paeth/XOR interference becomes generic across different geometric sources. The tested operator itself remains useful with other settings. |
| Original chroma rift, amplitude 10 | **CANDIDATE / mild neighbour** | Controlled motion and channel separation; useful starting point but modest compared with the stronger recipe. |
| Chroma motion wide, amplitude 24 | **PROMOTE** | Stronger temporal deformation with initial-frame colour contrast retained. Recommended default. |
| Chroma mid-normal / balanced | **CANDIDATE** | Clear source geometry and evolving separated colours, but initial-frame colour is muted. |
| Chroma wide rift with large normal-plane offsets | **CANDIDATE** | Strong glyph deformation and later coloured curls. Retain as an alternate rather than the default. |
| Initial contour river | **REJECT composition** | Coarse-band reconstruction introduces a source-independent grid that hides the desired contour motion. |
| Contour fracture | **PROMOTE** | Larger, readable source-derived breaks and bends. Recommended contour default. |
| Contour ellipse | **CANDIDATE** | Strong bounded region demonstration; the original outside the ellipse remains byte-exact. |
| Contour saddle stitch | **CANDIDATE** | Interleaves preserved original cells with damaged reconstruction; useful spatial-mask demonstration. |
| Contour flow normal / tangent / saddle | **REJECT compositions** | Long fine-cell walks after lowpass reconstruction become speckled on all three sources. Further knob accumulation would not justify these defaults. |
| Contour etched | **LAB** | Dense edge texture can be useful as a layer, but it overwhelms smooth contour structure. |

No new operator was added for the rejected compositions. The four wave2 operators retain their independently tested meanings and remain available as explicit ordinary stages. The existing R1 seven-macro catalogue and v1 canonical meanings are unchanged.

## Qualification scope

`tests/renaissance_wave2_macro_tests.cpp` exercises all four actual macro expansions, strict ordinary-genome roundtrip, duplicate-free instance IDs, deterministic expansion, eight explicit frames, frame-7 random access, held-score parity, source/genome receipt binding and singleton canvases. Structural operator oracles, arithmetic boundaries, frozen CPU goldens and sanitizer qualification are documented in `RAG_RENAISSANCE_WAVE2_STRUCTURAL.md`.

For a new finite gallery, build `examples/renaissance/wave2-macro-gallery.cpp` against the research IO and core libraries, then run it with a new output directory. Add `--final` to emit only the four curated macros (36 frames); omit it for the 16-recipe exploration gallery (144 frames). Validate its exact files with:

```text
python examples/renaissance/wave2-macro-review.py GALLERY --report REPORT.json --contacts CONTACT_DIRECTORY
```

The C++ producer expands the current research catalogue. To reconstruct a historical sheet after defaults change, use its manifest's complete stored genome and source recipe, rather than re-expanding the label. On Windows the native renderer accepts:

```text
FAULTMINE-render --frame 15 source.bmp recorded.genome.json replay.png
```

Its reported source and output identities must equal the selected manifest receipt. Presentation FPS does not affect these frames. Cloud and CI qualification does not constitute physical Windows owner visual acceptance.
