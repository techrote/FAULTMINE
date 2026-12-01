# Temporal score laboratory

Six authored scores compare a source cut that **retains memory** with the same cut that **resets memory**. Each score is 96 semantic frames at 384×256. The paired programs differ only in `reset_history` at frame 32; both reset again at 64. The source bank contains four deterministic procedural originals and two explicit transforms of the relay-garden original.

These are canonical CPU research studies, Draft/HOLD. The dispositions below are the temporal specialist's recommendations after inspecting the actual contact sheet and selected full-resolution frames. They are not owner artistic admission or physical Windows playback acceptance.

![Six temporal score studies](selected/score-temporal-contact.png)

## Recommended viewing order

Start with `ghost-orchard-carry.fmscore` and `ghost-orchard-reset.fmscore`. At frame 32 the carry version still contains the old ring/diamond scene, now bent into a dark, fibrous field. The reset version opens immediately into the new glyph source. By frame 36 the reset version has produced bright, split-colour ribbons while the carry version retains the old central mass. Their identical full reset at 64 makes both converge exactly to the same shattered tile field.

The second pair, `field-palimpsest`, exposes a different temporal personality: layered raster fields and bit strata. Its delayed colour and history-reduction differences are strong immediately after the cut but converge before the next shared reset. This is a useful finite-memory control alongside the recursively persistent motion study.

`decoder-parliament` is retained as a laboratory comparison. Early frames retain legible rings and block interruptions; prolonged corruption becomes dense coloured grain. The reset comparison is technically clear, but this particular high-persistence preset needs a more restrained reference-refresh/vector envelope before becoming an owner favourite.

| Study | Recommended disposition | Finding |
| --- | --- | --- |
| Ghost orchard, carry/reset pair | **PROMOTE** as an authored-score demonstration | Old geometry survives a source cut and follows an evolving motion field; reset produces a visibly different scene while the global clock continues. |
| Field palimpsest, carry/reset pair | **CANDIDATE** for artwork; **PROMOTE** as a temporal control | Strong scan/colour strata, useful finite-memory convergence, but the test-chart origin remains recognizable. |
| Decoder parliament, carry/reset pair | **LAB** preset | Distinct early block pathology; later grain reduces structural legibility. Keep the evidence, refine the preset rather than automatically admitting it. |

These dispositions concern the authored presets, not changes to the underlying operator versions.

## What was verified

The C++ laboratory harness rendered all 576 frames using reference score streaming and a separately advancing cursor. Every decoded RGBA buffer and every score receipt matched exactly. Each cursor executed 96 ticks; it did not restart a prefix for each displayed frame.

The independent Python verifier then checked:

- all six complete canonical score identities and every embedded keyframe genome identity;
- every frame's integer-interpolated genome against a separate Python implementation of the policy used by these temporal recipes;
- every source-cue selection and source-cue origin;
- all 576 frame-identity bindings;
- all 576 BMP-decoded canonical output identities and all six source identities;
- exact pair equality at frames 0–31 and 64–95.

At frame 32 there are 98,304 pixels per image. The actual pair differences are:

| Pair | Changed pixels at 32 | Mean absolute RGB-byte difference at 32 | Changed pixels still present at 63 |
| --- | ---: | ---: | ---: |
| Ghost orchard | 98297 | 45.282 | 98104 |
| Decoder parliament | 98304 | 46.661 | 98131 |
| Field palimpsest | 98304 | 60.565 | 0 |

These measurements establish different memory behavior. They are not aesthetic scores. Complete measurements are in `independent-verification.json`; per-frame canonical receipts remain in each `.frames.json` file.

## Durable contents and reconstruction

The six `.fmscore` files are strict canonical scores. Their materialized normalized source images are in `sources/<source_identity>.bmp`, matching the research score-bundle layout. `source-recipes.json` retains the generated-source specifications and explicit transform provenance. The selected PNGs preserve full 384×256 RGBA pixels; their frame numbers map directly to the relevant `.frames.json` receipt.

The contact sheet is a nearest-neighbour presentation reduction with labels. It is not a canonical specimen. No PNG container hash substitutes for decoded pixel identity. `artifact-hashes.json` records transport hashes for the listed retained files, separately from canonical score/image identities.

The complete 576-frame BMP set and three paired animated GIF previews were generated in cloud scratch. To keep the repository review compact, this checkpoint retains ten full-resolution selected PNGs and the contact sheet, while all frames remain reconstructible from the scores, source bank and harness. The GIFs are explicitly labelled previews: their 12 FPS presentation rate, reduced size and palette do not participate in score semantics.

Build the optional `../score-temporal-lab.cpp` harness against the updated canonical `faultmine_core` library with C++20 and include paths `include` and `src`. Run it with a new output directory; it refuses an existing destination. Then run:

```text
python examples/renaissance/score-temporal-review.py <new-output-directory>
```

The Python helper uses Pillow only for independent BMP normalization and review presentation. It is a developer tool, not a Windows application runtime dependency. Its interpolation oracle is deliberately scoped to these exact temporal recipes, whose numeric parameters are all ranged; it is not a replacement general score parser.

## Performance evidence

`performance.json` is an actual Linux x64 GCC 14.2 Release measurement from 2026-12-01. The standalone `../score-temporal-performance.cpp` reproduces two three-operator/three-source workloads with evolving keys, a source cut and a targeted reset. Each timing is the median of three complete runs. All per-frame and output identities matched across reference streaming, incremental cursor playback, and independent frame requests.

| Canvas / sequence | Reference stream | Cursor preparation | Cursor playback | Independent frame requests |
| --- | ---: | ---: | ---: | ---: |
| 384×256 / 36 frames | 209.332 ms | 6.686 ms | 209.182 ms | 2794.710 ms |
| 1920×1080 / 12 frames | 1556.860 ms | 127.978 ms | 1509.500 ms | 8434.650 ms |

The 36-frame cursor executes 36 ticks instead of 666; the 12-frame cursor executes 12 instead of 78. The observed gain comes from avoiding repeated prefixes, with exact canonical receipts preserved. At 1080p this workload still averaged about 126 ms per cursor frame after preparation on the cloud host; no native real-time claim follows from the smaller review workload. GPU output is not involved.

Core score/cursor tests compiled warning-clean under GCC with `-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror`, and the substantive replay/schema/history/cancellation suites passed. The visual harness and benchmark used Release optimization and the existing Release CPU operator library. Native Windows source decoding, native authoring/playback interaction and owner visual evaluation remain separate integration gates.
