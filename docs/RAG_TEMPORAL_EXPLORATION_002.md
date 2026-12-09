# Temporal exploration 002 — actual search, correction and ordered morphs

Experimental / Draft / HOLD. This experiment uses the shipped exploration and
score tools. It changes no operator, entropy, genome, mutation, or replay
semantics. The selected photograph remains the exact pinned NASA source from the
mission's source dossier; no external decoder laboratory is invoked.

## Fixed source, anchor and finite search

The source is the canonical 384×256 RGBA BMP
`nasa-earthrise-as11-44-6550.bmp`, normalized identity
`0dfddb8f2ad35e5a0d8b5983363fa21e939a8730663b1209e4388a27e4f971a0`.
Its file SHA-256 is
`30ccd41fb61d2244c2a4c62559bcfcda8dc526ac0ab958c23b8649feab291356`.
The retained anchor comes from edition 2 `01-vault-ignition` key 02, whose
canonical genome bytes also occur in exhibition `05-photograph-ignition` key 02:
`dbaeb0bf65b9a56b3bd3549c10c9879074de9d6973a3ca2cb08124540465b932`.
Search renders that constant stack from a fresh tick-zero state. It does not
claim to resume the original exhibition frame-100 state.
The retained original score is the procedural base work, identity
`c22c3607d3b9ea636481b95d1bc231be67eade1a20e05eeace97406c148efb9b`;
its anchor appears at tick 60. This origin has neither a manual-origin companion
nor a typed trajectory. The photograph is the independently pinned source for
the new fresh-history search, not an invented photographic ancestor.

Both search requests use 24 candidates, three epochs of eight, fixed low-radius
temporal-family mutation, seed `2026120902`, ordinals 8192–8215, and an anchor
refresh every eight tasks. The target tick is 95 and the explicit temporal
reference tick is 63. Directional intent asks for increasing `temporal-change`
with minimum progress 64 and brightness constrained to 2000–30000. The complete
structural `fault.address-fracture` operator is locked. The temporal operator's
clock, seed mode, seed radius, seed threshold and seed coordinates are locked.
Other temporal genes retain their ordinary mutation semantics; phenotype
direction does not silently become a numeric gene-direction restriction.

Each request uses one worker, a 128 MiB worker-memory admission ceiling,
48 MiB output ceiling, and at most 512 Mi pixel-operator visits. Its calculated
work bound is 471,859,200 visits and conservative worker/source estimate is
32,899,072 bytes. The two distinct campaigns together declare 943,718,400 visits;
that aggregate is deliberately reported separately from each campaign's limit.
The complete two-campaign/two-sequence delivery is capped at 150 MiB. Independent
Python contact/measurement processing declares a separate 256 MiB reserve.
None of these figures is measured process RSS or GPU presentation timing.

## Preserved negative and bounded correction

| Campaign | Archive x range | Identity | Actual result |
| --- | --- | --- | --- |
| Original | 0–8192 | `d4a11e3945033f39358eaf0b65dcefcdce7c918406779a88ebb99067098a9be6` | 0/64 occupied cells |
| Corrected map | 0–65535 | `d57d45e21158c8126c251616475aa7e1881a2a2983d3cd59f1c41624f288bb2e` | 1/64 occupied cells |

The initial x range was too narrow: the anchor's measured temporal-change axis
was 28126. This was an actual setup mistake, preserved as negative evidence.
The corrected campaign changes only `grid.x_max`; source, anchor, seed, locks,
ticks, objective, bounds, workers and all other request fields remain identical.
All 24 resulting candidate genomes are byte-identical between the two campaigns
in this directional search. Their campaign identities and archive receipts are
distinct. The original campaign is not rewritten or relabelled.

Each campaign has five direction-admissible candidate records, representing two
distinct admissible pixel identities. Nine distinct target pixel identities
exist across the anchor and 24 candidates; many low-radius descendants are
duplicates. The populated corrected map is therefore a small measured result,
not a claim of broad coverage or certified aesthetic quality.

## Actual selected lineage and two matched continuations

The first useful branch changes `active_ticks` from 4 to 5 at ordinal 8203:
`405a4e6273db298a90849796f425718fcf552beced716937b623c1d685315109`.
Two later candidates descend from that exact genome:

| Candidate | One changed gene relative to 8203 | Genome identity |
| --- | --- | --- |
| 8212 | `xor_mask` 64 → 63 | `d7530f7ca9cb0efb8324221fa0bb4908d4e375aa8d433673fc698387bdb05613` |
| 8213 | `boundary` wrap → clamp | `33f380aa590539fd1d08d92ac75665ca438c6b19e1095ffcfda59ec721dbab1e` |

Both endpoints reduce the scalar directional objective. Their retention is an
explicit artistic choice after viewing all 25 target thumbnails and actual
full-resolution tick-63/tick-95 comparisons. The original exploration receipts
and ordered ancestry remain available to inspect that decision.

The two exported morphs keep the original campaign's exact ordered parent pairs
`[8203,8212]` and `[8203,8213]`. They use six explicit keys at ticks
0, 12, 24, 48, 72 and 95, ordinary morph policy 1, and the same meaningful locks.
Each sequence has 96 distinct canonical frame identities. They share their first
36 frames, diverge at tick 36, and have 156 distinct identities in their union.

| Work | Score identity | Typed trajectory identity |
| --- | --- | --- |
| `01-bitplane-threshold-morph` | `8734424068cd85eb0b8eec3ac16279b41b328fd3fa7a3f47ab2b0b58da4d95c2` | `669b5ad66e4d8750c93a2e6a038b4c2f69330ef68879499eaed2f91dbb36032d` |
| `02-boundary-clamp-morph` | `92f966b4bfaaae74b73c75a7b88dd8b92934792a1d0527d72fcade0dc2c6fe21` | `0f8720922943d8d6d484706c59ed52375660cf137d9a68452cbcc6010c4428e5` |

Actual exported contacts show an expanding diamond/prism field and displaced
Earth echoes, followed by different boundary/bitmask behavior. The early motion
is shared. These are useful as a matched comparison, not two unrelated hero
works. This statement is based on contact sheets and exact frame comparison;
playback judgement and final owner selection remain separate.

## Reproduce and verify

```text
python scripts/run-temporal-exploration.py --tools PORTABLE/tools --source NASA.bmp --anchor EDITION2/01-vault-ignition/key-02.fmgenome --origin-score EDITION2/01-vault-ignition/piece.fmscore --out temporal-exploration
```

Default `--phase all` creates or resumes both exact searches, verifies each,
creates both ordered morphs, exports every frame and verifies every sequence.
The optional phases are `search`, `corrected-map`, `promote`, and `verify`.
`--observed-attempt docs/audits/temporal-corruption-002/evolutionary-search-observed.json`
retains the earlier lost-host attempt separately when reproducing the complete
historical audit. Exact input and selected parent identities are checked before
promotion. `--source-revision` records a build label; executable file hashes are
always captured. No parent exported frame cache is required.

Every authoring external command has its exact argument vector, UTC start,
elapsed time, exit code, stdout and stderr retained under `attempts/`. Requests, source and
anchor provenance, candidate projects, original exploration records, score
proofs and standalone frame receipts remain inspectable. Each sequence includes
an editable initial stack, key genomes, player, contact sheet and all thirteen
full-resolution temporal measurements. `analysis-provenance.json` identifies
the independent Python integer implementation and distinguishes the reported
C++ analysis-contract memory model from actual Python process memory.

Independent research verification checks normalized source/pixel identities,
all 48 search descriptor components, named axes, constraints, archive bins,
representatives, primary locks and ordered parent bindings. Morph derivations
are independently recomputed from their ordered parents. All thirteen sequence
metrics and null-availability cases are recomputed from all frames. Separate
native CPU replay compares canonical pixels and receipts. Verification does not
repair missing authored assets.

### Whole-root read-only verification

```text
python -B scripts/run-temporal-exploration.py --tools PORTABLE/tools --out temporal-exploration --phase verify --report OUTSIDE/temporal-exploration-verification.json
```

`--phase verify` enters a separate path before any directory creation, input
staging, attempt logging or postprocessing. It reads the retained inputs and
rejects `--source`, `--anchor`, `--origin-score` and `--observed-attempt`.
It never updates `attempts/`, `exploration.receipt.json`, verification receipts,
contacts, analysis, projects or key genomes. Both works' required editable and
measurement files are checked before any native replay. A missing key is a
failure; it is not regenerated.
The origin score's exact pinned identity, every normalized origin-source
identity, every key genome and the exact anchor-selection record are checked.
Unknown or orphan origin companions are rejected. This validates the retained
procedural provenance without needing its original exported frame cache.

The verification report goes to stdout. Optional `--report` must resolve outside
the supplied root; the external file is replaced atomically. An inside-root
report path is rejected, including a path whose parent symlink resolves into
the root. A nonexistent verification root is not created. Imported Python
helpers do not create adjacent bytecode caches.

Before and after the operation, including ordinary failure paths, the verifier
hashes every file and records every file and directory name, modification time,
mode and file identity. Any difference fails verification. Access times are
excluded because merely reading files can update them. This is a run-local
immutability witness; device/inode/timestamp values are not portable provenance
identities. The separate portable evidence digest retains explicit UTF-8 path
component ordering on Windows and Linux.

A full verification performs two native search replays and two native 96-frame
morph replays, followed by independent research, trajectory, project, contact
and all-thirteen-metric checks. Its combined declared CPU work bound is
981,467,136 pixel-operator visits across four individually bounded operations.
New command conditions and timings are reported outside the root; they do not
rewrite the original attempted-cost history.

The integration regression uses complete real output:

```text
python -B tests/test_temporal_exploration_readonly.py --tools PORTABLE/tools --campaign temporal-exploration --report OUTSIDE/temporal-exploration-readonly-tests.json
```

It independently snapshots the complete original root, runs the actual successful
verification CLI, then checks an isolated full copy missing the second work's
`key-03.fmgenome`. The missing key must remain absent and no native command may
start. It separately alters the retained origin score and anchor-selection
record, and exercises a report inside the root and a nonexistent root. All
six invocations retain their real results outside the supplied campaign. This
regression adds one full verification, not six full replay sweeps; all five
failure cases stop during preflight.

For package integration, the script must sit beside `verify-temporal-review.py`
and `verify-research-review.py`. The tools directory contains
`FAULTMINE-explore[.exe]` and `FAULTMINE-score[.exe]`. `--out` names the common
delivery root, not one of its children: `campaign/`, `campaign-corrected-map/`,
`01-bitplane-threshold-morph/`, `02-boundary-clamp-morph/`, `inputs/` and `origin/`
retain their existing relative layout. The ordinary generation command above
resumes fixed existing requests when rerun. Read-only verification requires
neither the parent exported frame cache nor the original external input paths.

## Actual attempts, costs and recoverability

The first search completed in 56.795916 seconds before an executor reset removed
the transient output. Its already observed receipt was preserved in a cloud
blob; the unread full checkpoint was explicitly not claimed recovered. The same
request was then regenerated in 53.714385 seconds, reproducing the campaign and
selected parent identities. The corrected-map search took 45.189541 seconds.
Full native search verification sweeps took 43.348269, 40.835679 and 39.838703
seconds, including one repeated verification during orchestration recovery.
Independent corrected-map inspection took 7.232374 seconds.

The first morph's CPU export and replay passed, then independent contact checks
caught a Python BMP row-orientation defect. The two rejected disposable assets'
hashes were retained; only their contact/cover files were rebuilt. An analytical
2×2 RGBA/BGRA bottom-up vector now guards the helper. Canonical CPU frames and
receipts were untouched. This failed postprocessing attempt remains recorded;
its duration was not separately measured. No assertion or admission limit was
relaxed. A later attempt to store a complete local backup ZIP stopped at the
explicit free-space reserve; its incomplete file was removed and no complete
archive was claimed.

Including recovery and verification, the actual record contains three completed
search sweeps, three search verification sweeps, three morph exports and three
morph verification sweeps. Their bounded rendering cost totals 2,831,155,200
search/replay pixel-operator visits plus 113,246,208 morph visits. Recorded
external command time totals 292.003846 seconds; independent descriptor/contact
processing and host reconnect time are separate. The individual attempt files
retain every measured command duration and condition.

The delivered tree stored 129,259,129 bytes when qualified, below 150 MiB. A
separate 2,885,705-byte persistent recovery ZIP contains authority files,
sources, projects, both viewed contacts, reproduction scripts and five exact
witness frames per morph. It explicitly does not contain every exported frame.
Its 477 entries passed CRC checks; SHA-256 is
`7ae642fd5bdec513c8dbd5d3e2d2c2f923f0054029854cd22c818da2214191be`.
Hosted exact-source packaging and physical owner admission remain the parent's
responsibility.

## Fresh recovery and whole-root qualification

A subsequent executor loss removed the complete transient tree. Its durable
authority checkpoint and the earlier failed conditions remained separate. A
fresh reproduction with the exact `f86a11842e67954b73480d153a43b0412608be73`
Linux tools regenerated both campaigns and both morphs. The original campaign
still had 0/64 occupied cells and the corrected campaign 1/64. Both morph evidence
digests were identical to the earlier completed outputs. The fresh tree stored
128,662,692 bytes; its own ten native command records total 193.027563 seconds.
Those are new measured attempts, not replacements for the earlier timings.

The six-case whole-root regression then passed **45 checks in 117.817056 seconds**
against that complete actual tree. Its successful CLI verification took
111.698167 seconds and performed native search replays of 41.716227 and
44.644613 seconds, plus morph replays of 1.943391 and 1.850529 seconds. All 767
entries were unchanged, including directory modification times. The before and
after run-local snapshot digests both were
`f5c6dfb9daf459a681702a4d7fc5a591f8d717d15e9e2301a4a21f98f95dd90e`.
The missing-key, altered-origin-score and altered-anchor-selection fixtures all
failed before any native command, retained their altered bytes and timestamps,
and did not repair files. Inside-root reporting and nonexistent-root checks also
failed without creating their forbidden destinations.

The historical figures in the preceding section describe the first preserved
delivery before this later host loss. Including this fresh reproduction and the
strict verification, the observed exploration-only record has five search
generation sweeps, seven search replay sweeps, five morph exports and seven
morph replays. Their combined bounds are 5,662,310,400 search/replay visits plus
226,492,416 morph visits. All completed native command durations total
575.186168 seconds. These aggregates span multiple separately bounded attempts;
they are not a single campaign admission, wall-clock mission duration or process
performance claim. Independent processing, fixture copies and host reconnect
time remain separate. The strict verifier wrote its additional conditions and
timings only to the external regression report; the complete campaign root and
its earlier attempt ledger were unchanged.

This additional regression was executed on Linux. Hosted Windows qualification
and the physical owner review remain separate gates; the portable harness is
included so the same full-tree check can run with Windows native tools.
