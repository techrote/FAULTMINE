# Research workflows: authored scores and excavation campaigns

Status: additive FAULT-RENAISSANCE-001 research, **Draft/HOLD**. These tools and
controls do not change v1 genome identities, the seven first-wave macro recipes,
the policy-1 topology mutation pool, or canonical CPU authority. Owner physical
Windows visual acceptance remains required before promotion.

## What to open

`FAULTMINE.exe` retains the ordinary stack editor. The **Renaissance** menu adds
four explicit reconstruction macros and deterministic source generation. The
**Score [research]** menu opens a `.fmscore`, authors a score from the current
stack, and exports score review bundles. `FAULTMINE-score.exe` provides the same
CPU sequence/export service headlessly. `FAULTMINE-explore.exe` runs bounded,
resumable phenotype campaigns and writes an offline navigator.

A `.fmscore` is the strict canonical score JSON. Its directory contains
`sources/<normalized-source-identity>.bmp`; source paths are derived from the
identity, never taken from untrusted JSON. The complete normalized bank is
portable. A generated-source ledger, when present, retains the original
generated images and every explicit transformation as well.

## Author a score in the native application

Load or generate a source, choose a macro or edit the stack, then choose **Begin
96-frame draft from current stack**. This captures the initial genome, source,
and mutation locks. The draft is independent of later ordinary editor changes.
Set a different duration before adding keys if needed; duration is an explicit
frame count and does not grow silently.

Move the existing temporal transport to a later semantic frame, change numeric
or discrete parameters, then capture a **morph** or **hold** key. Morph means
integer-rational interpolation into this key from the previous key. A hold keeps
the preceding genome until the new key's exact frame. Compatible keys retain
the same root seed, ordered operator identities, types, versions and parameter
keys. Primary locked values cannot change. A rejected edit leaves the draft
unchanged. This draft workflow does not author topology transitions.

To make a source cut, load a same-size image, seek the intended frame and capture
the cut with **carry history** or **reset history**. The normalized source bank
deduplicates identities. The global semantic frame never restarts at a cut.
Capture a reset for the selected operator or all histories when a particular
rupture is wanted. Keys, source cuts and history resets each append in strictly
increasing order within their own cue kind; different kinds can share a frame.

Save a new `.fmscore` or choose **Preview draft**. A preview owns an independent
immutable cursor and leaves the draft available when playback closes. Native
playback hides ordinary editing controls, blocks tray/edit shortcuts, disables
proxy substitution and shows the complete score identity, current genome and
frame receipt. Space plays; arrows seek one frame; Home selects frame zero; B
toggles the exact selected normalized source. The scrollbar selects semantic
frames. Playback rate is presentation-only. Backward seeks replay from the
defined initial state; forward seeks evaluate only missing ticks. Long native
seeks report progress and can stop on Escape after a complete canonical frame.
The identity inspector and cue list are selectable, scrollable read-only controls.

**Close playback / restore editor** restores the prior session, including source,
genome, locks, project path, selected frame, view and proxy preference. Score
pixels never become a fake v1 project lineage entry. A score frame depends on
its complete score and source bank, not only the displayed current genome.

The trajectory submenu creates a 96-frame, eight-key path through structure,
temporal, mask or all genes. It starts with the exact current specimen and keeps
its locks. Seven independently addressed descendants traverse low, medium and
high radius; explicit key placements are 0,13,27,40,54,67,81,95. Its preview and
exports retain the exact derivation sidecar, including ordered parent genomes.
The underlying ordinary score remains sufficient to reproduce every pixel.

## Generate and render a headless score

From the portable package directory, these commands use no Python, Node, network
service or external decoder:

```powershell
.\FAULTMINE-score.exe demo --out wavelet-score --recipe wavelet-tide --frames 48
.\FAULTMINE-score.exe inspect --score wavelet-score/piece.fmscore
.\FAULTMINE-score.exe render --score wavelet-score/piece.fmscore --out wavelet-review
.\FAULTMINE-score.exe render --score wavelet-score/piece.fmscore --out wavelet-review --verify
```

Open `wavelet-review/OPEN-SCORE.html` for offline playback, exact frame receipts,
source comparison, cue jumps and downloads. The player displays already rendered
canonical frames; browser scheduling and playback FPS cannot change their pixels.
It does not autoplay. The downloadable `.fmscore` and materialized sources can be
opened in the native application.

Demonstration recipes are `wavelet-tide`, `chroma-rift`, `ghost-cut`, `ghost-reset`
and `raster-score`. Their source movement is an explicit bank of crop transforms
from two deterministic origins. The ghost pair has identical source/genome
content and differs only in the source-cut history-reset flag. Demo duration is
8..256 frames. `--pattern`, `--seed`, `--width` and `--height` are explicit inputs.

For existing work, create a score from one or more ordered sources:

```powershell
.\FAULTMINE-score.exe create --out piece/piece.fmscore --source source-a.png --source source-b.png --genome start.genome.json --toward end.genome.json --frames 96 --source-mode ping-pong --source-every 3
```

Windows input goes through the existing WIC normalization contract. Cloud
portable qualification accepts only the exact checked research BMP adapter.
Repeated source paths remain repeated entries in the source cue even when the
bank deduplicates their normalized identity. `--toward` is optional; compatible
morph semantics are the same as native authoring. Source modes are `hold`,
`loop` and `ping-pong`.

Create a custom trajectory with explicit duration and placement:

```powershell
.\FAULTMINE-score.exe trajectory --out path/piece.fmscore --source source.bmp --genome anchor.genome.json --family structure --frames 96 --keys 8
.\FAULTMINE-score.exe trajectory --out morph/piece.fmscore --source source.bmp --genome anchor.genome.json --toward destination.genome.json --frames 96 --key-frames 0,24,48,72 --transition morph
```

The second command explicitly holds its final key from frame 72 through 95.
`--keys` uses integer-floor evenly spaced positions through the last frame;
`--key-frames` accepts 2..64 strictly increasing positions beginning at zero.
`--transition hold` makes exact stepped changes. An excavation expands through
low/medium/high radius unless `--fixed-radius` is set; an explicit `--radius`
requires that flag. Typed family, ordinal, numeric direction and lock choices
are retained in `piece.trajectory.json`. A two-parent `--toward` morph rejects
excavation-only options. Loading or exporting a trajectory replays its derivation;
changed or missing retained proof cannot be silently substituted on resume.

The shared exporter accepts at most 512 selected frames per invocation, a default
256 MiB output ceiling and an explicit ceiling up to 1 GiB. A nonzero `--begin`
still reconstructs all earlier semantic history; it does not invent a new initial
state. `--end` is exclusive. Use `--stop-after N` to leave a deliberate partial
checkpoint, then repeat the identical score, range and destination with
`--resume`. Existing frames and receipts must match fresh CPU replay byte for
byte. `--verify` performs the complete declared range and creates no files.
The native exporter shares this service and can stop after a complete frame on
Escape.

Completed bundles contain `render.plan.json`, `piece.fmscore`, normalized sources,
BMPs and whole-score receipts under `frames/`, `frames.json` and the player. A
partial bundle has its plan and completed frame/receipt pairs but no misleading
complete player. The plan binds the exact optional generated-source ledger.
Changed, missing or unrelated provenance cannot be silently attached on resume.

## Mine a territory with inspectable search intent

In the native **Explore [research]** menu, **Mine around current specimen**
captures the full normalized source, canonical genome, locks, current frame and
an editable anchor project. Choose a family, coverage/neighbour/directional
intent, starting radius and a 1..64 specimen budget. A previous-frame reference
is explicit. Neighbour distance and directional measurements are displayed as
settings; they do not express artistic quality.

The native tool runs the packaged `FAULTMINE-explore.exe` directly, with quoted
Unicode arguments and no command shell. It completes at most four new specimens
per batch. **Finish batch, then stop** retains a clean checkpoint and navigator;
**Resume saved campaign** continues it. Each resume verifies the existing
observations with fresh CPU replay before deriving further candidates. The
editor remains unchanged and its mutation shortcuts are blocked while a batch
is active. Native capture is capped at four megapixels; the CLI has its own
explicit limits. The snapshot, completed campaign and process logs remain in
the chosen directory. **Verify last campaign** replays all retained results.

```powershell
.\FAULTMINE-explore.exe start --out structure-campaign --macro wavelet-tide --count 64 --epoch 8 --family structure --radius low --workers 2
.\FAULTMINE-explore.exe verify --out structure-campaign
```

Open `OPEN-EXPLORATION.html` in the output directory. The navigator provides a
gallery, fixed named-axis coverage cells with all members, parent jumps, A/B
wipes, eight separate distance contributions, the exact retained search request
and browser-local favourites. Exported favourites are an explicit review choice;
they do not rewrite canonical campaign state or declare artwork admitted.

For “more like this, but disturb structure”, use `--genome` and `--source` with
`--family structure --intent neighbour`. Whole operator and parameter locks are
accepted as `--lock-operator INSTANCE_ID` and
`--lock-parameter INSTANCE_ID:PARAMETER`. `--family mask` isolates mask genes.
Temporal campaigns specify `--frame N --reference-frame M`; every observation
replays the candidate's fixed genome from zero through the required frame.
This differs explicitly from an authored score carrying history across changing
key genomes.

Coverage intent preserves a fixed, inspectable grid. Neighbour intent ranks
distance from the anchor under eight published integer weights. Directional
intent requires movement on a named measurement and can retain independent
range constraints. Examples of axes are `edge-energy` and `colour-separation`;
use the documented names in `RAG_EXPLORATION_CAMPAIGNS.md`. These measurements
describe differences and archive coverage; no number claims artistic quality.

The population budget is 1..1024 candidates, epoch size is 1..64, grid dimensions
are at most 32 by 32 and worker count is 1..4. Parent choices and adaptive-radius
changes occur only at complete epoch boundaries. Candidate ordinals are exact
unsigned 64-bit values; HTML presentation preserves values above JavaScript's
safe-integer range as decimal strings. Different worker counts and staged-file
crash resumes produce the same retained campaign.

`--stop-after N` bounds new evaluations in a run. Continue with
`FAULTMINE-explore.exe resume --out DIRECTORY`; the retained request cannot be
overridden. Resume and verify re-render the anchor and all retained observations
before trusting them for future parent selection. A resealed checkpoint
containing invented image descriptors is insufficient. Existing output must
match fresh canonical images, descriptors, genome identities and derivations.

The default admission ceilings are 256 MiB output, 512 MiB estimated working set
and 2048 megapixel-ticks of declared work. Flags can raise them within explicit
limits. The working-set value is a conservative admission estimate, not an OS
RSS limit; allocator, hashing and runtime transients are measured separately.
No proxy output is accepted as a canonical observation.

`campaign.plan.json` retains the initial request, `campaign.checkpoint.json`
retains exact progress and archive state, and each specimen has normalized output,
genome, evaluation and derivation records. GUI-importable `.fmproj` files are
explicit imported roots; they do not invent legacy policy-1 ancestry. The
campaign checkpoint and derivation sidecars preserve the exact research parents.

## Output and qualification boundaries

Both tools refuse destructive collision replacement. Writers reserve a small
`.faultmine-writing` directory and publish completed files atomically through a
private `.part` directory. A crash during publication can leave a reservation;
inspect the interrupted process/output before removing its stale reservation.
Ordinary resume accepts existing content only after exact comparison. A writer
cannot run concurrently against the same output directory. Read-only verification
does not acquire a write reservation or repair an incomplete bundle.

`tests/test_research_tools.py` exercises actual binaries, including staged-file
recovery, worker-order invariance, corruption and resource rejection.
`scripts/verify-research-review.py` independently checks normalized pixels,
identities, descriptors and provenance; `--native` additionally requests fresh
CPU replay. Consistency-only checks are labelled separately from native truth.
The Windows gate runs the CLI cases and `FAULTMINE.exe --score-self-test` in
Debug and Release. The native test exercises real Win32 controls, shuffled seeks,
editor isolation and shared CPU exports. It is automated qualification and does
not substitute for the owner's physical visual acceptance.

See `RAG_SCORE.md`, `RAG_SOURCE_PROVENANCE.md`,
`RAG_EXPLORATION_CAMPAIGNS.md` and `RAG_RENAISSANCE_WAVE2_STRUCTURAL.md` for the
complete individual contracts and measured limits.
