# Coverage and neighbour exploration: actual visual review

Status: engineering review, Draft/HOLD. These examples demonstrate the effect
of an explicit search intent. They are not automatically admitted artworks.

## Controlled comparison

Both campaigns use the same normalized 256 by 192 relay-garden input,
wavelet-tide anchor, search seed `20261201`, structure gene family, initial
medium radius, 48 candidates, eight-member epochs, output frame 2 and reference
frame 1. Radius adaptation and the default eight-task anchor refresh are
enabled. The fixed 8 by 8 grid uses edge energy and spatial variation, each
with its full declared 0..65535 range. All eight distance weights are one.

The source was generated internally with source laboratory version 1,
pattern `relay-garden`, dimensions 256 by 192, and seed
`ffffffffffffffff`. Its normalized identity is
`cb87d0f6d59f6cc79b80cb9e668e1bd27335733621b1ea2a1a58d5a7536603f9`.

| Observed result | Coverage request | Neighbour request |
| --- | ---: | ---: |
| Candidate budget completed | 48 | 48 |
| Candidate observations admitted by intent | 48 | 17 |
| Occupied fixed cells | 7 of 64 | 1 of 64 |
| Declared maximum reference distance | Unbounded | 10000 |
| Example specimen | 26 | 27 |
| Example reference distance | 43884 | 9531 |
| Example parent reason | Coverage frontier | Phenotype neighbour |
| Example ancestry | Anchor → 4 → 15 → 26 | Anchor → 7 → 10 → 27 |

The retained anchor adds one specimen and one admitted observation to the
candidate totals displayed in the browser. The candidates share the same
first epoch; later parent and radius choices follow their distinct declared
intent. These counts describe this exact request, not a general superiority
claim about either search mode.

## Inspected examples

![Coverage anchor and specimen 26](research-navigation/coverage-specimen-pair.png)

Coverage specimen 26 reconstructs the diagram as a sharp woven grid and thin
coloured contours. Its centre and circular structure remain legible while
the anchor's larger blurred bands are replaced by dense repeated texture.
The result can look more orderly than the anchor even though its measured
distance is much larger. A distance maximum is therefore an informative
comparison example, not a measure of greater artistic danger or quality.

![Neighbour anchor and specimen 27](research-navigation/neighbour-specimen-pair.png)

Neighbour specimen 27 retains the anchor's dark purple/green balance and
central motif while reorganizing the horizontal smears and sharpening the
concentric arcs. This is a useful example of local structural exploration:
the chosen neighbourhood permits visible reconstruction changes while
retaining much of the surrounding phenotype. The chromosome scaffold and
representation-family operator remain governed by the frozen family policy.

The two shown examples were selected as contrasting diagnostics for the
browser workflow. The other retained candidates remain available for human
comparison; the search did not remove candidates merely because their intent
constraints failed.

| Distance component mean | Coverage 26 | Neighbour 27 |
| --- | ---: | ---: |
| Luminance histogram | 2892 | 881 |
| Colour histograms | 5058 | 1721 |
| Spatial layout | 5949 | 1439 |
| Edges | 11626 | 1501 |
| Channel separation | 1862 | 224 |
| Symmetry | 5973 | 1972 |
| Texture | 10524 | 1793 |
| Temporal change | 0 | 0 |

The browser's integer comparison matched the independent Python calculation
for every component and the weighted total. The temporal component is zero
for these static genomes at the supplied reference frames. Authored moving
image continuity is qualified separately through real score exports.

## Source and derivation inspection

The navigator now places the normalized input beside the selected canonical
output and provides an input/output wipe. Its visible policy summary states
the actual family, distance bound, constraints and locks before the user
opens the detailed request. Parent paths, ordered derivation links, complete
genome/project files and the campaign checkpoint remain directly inspectable.

The authored score surface retains the source toggle and now exposes the
current normalized source's full identity and download. Generated-source
exports show the exact ledger identity, ledger download and unique original
images; ordinary source inputs show only their normalized-image provenance.

![Generated-source provenance panel](research-navigation/score-provenance-panel.png)

The inspected generated-source score contains 16 frames and two genuine
originals. A separate real 12-frame, four-key excavation trajectory carries
its validated `.trajectory.json` download and identity. The original source
and trajectory records remain separate from canonical frame receipts.

## Qualification and retained identities

Offline Chromium checks passed at 1440 by 1000 and 390 by 844. They exercised
both complete campaign galleries, source and A/B wipes, exact descriptor
distances, archive cells and members, parent navigation, admission filters,
local favourites and provenance-preserving choice export. Every score frame
loaded its exact receipt and current source identity. Play/pause, cue jumps,
source toggles, original-image/ledger links, trajectory downloads and mobile
layout passed. Five malformed metadata forms were rejected before any
external request. There were no JavaScript errors, external network requests
or horizontal overflow, and package file bytes and modification times stayed
unchanged.

Coverage campaign identity:
`f2a9046e92b9780c701aa0246f990bc2e4d68080b94c72e203c9014c22b327eb`.
Neighbour campaign identity:
`3e1450ee0f5a1dd60ef34c3cdababf3615ffeb57634aca704d912e3bb3c0684c`.
Generated-source score identity:
`f727e8983039b2e07e7bf0841aa3e2a8fc4fd5339548045338e2db301e152b94`.
Trajectory score identity:
`ca95d03813eb44635ef20b3f3fe5730d5c2748789aa0339e730d3663a9555a6c`.

`research-navigation-browser.json` records the exact manifests, header hashes,
selected genome/pixel identities, component values and screenshot hashes.
`tests/test_research_browser.py` repeats the workflow against supplied review
directories. This is cloud browser qualification; physical Windows and owner
visual acceptance remain separate gates.
