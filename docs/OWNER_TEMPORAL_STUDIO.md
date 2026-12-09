# FAULTMINE temporal studio — owner workflow

**Disposition: Experimental / Draft / HOLD.** This guide describes the native Windows temporal studio and its exact replay files. The evaluator's build receipt identifies the source revision being evaluated. Physical owner review and operator admission remain separate decisions.

## Start and verify

Extract the complete portable evaluator into a new directory. Run `VERIFY-TEMPORAL.cmd` to perform the package's read-only verification, then run `START-TEMPORAL.cmd` to open its review page and native application. Consult the verification report if a command fails; keep the extracted directory and its evidence intact.

Save personal scores, measurement JSON and exports in a separate work directory, for example `Documents\FAULTMINE-works`. The evaluator inventory deliberately detects additional or changed files, so personal saves inside its directory would change what that inventory verifies.

Open an authored sequence with **Score [research] → Open authored score...** and choose its `piece.fmscore`. The review page identifies each work's folder. An initial `.fmproj` is useful for its source and operator stack; the `.fmscore` carries the authored timeline, source cuts and reset cues.

## Continue a retained work

1. Open a work's `piece.fmscore`. Use **Play**, **-1**, **+1**, **Frame 0** and the timeline slider to inspect its motion. The status reports exact frame and replay state. In score playback, Space plays or pauses, Left/Right seek one frame, Home returns to frame zero and B toggles the source view.
2. Pause near a region you want to change and choose **Edit draft**, or **Score [research] → Continue score as editable manual draft**. The editor selects the existing authored key at or immediately before that displayed frame and moves to that key's exact tick.
3. Select an operator and edit its typed parameter through the ordinary editor controls. Apply the parameter edit, then choose **Score [research] → Replace existing key at current frame**. This replaces that exact existing key while retaining its outgoing transition, source cuts and resets. Existing captured mutation locks still apply.
4. Choose **Score [research] → Preview draft**. This reconstructs the complete authored history and opens score playback. The ordinary editor preview shows the selected stack; use Preview draft to assess its position in the full temporal composition.
5. In playback, use **Analyze/resume**, **Strip**, **Pin A** and **A/B** as described below. These controls operate on the previewed score and do not edit its keys.
6. Choose **Close** to return to editing. Repeat the edit, Replace and Preview steps until the new sequence is ready. To add a later key, move to a later exact frame and use the capture commands. Replacing an existing key never inserts another key implicitly.
7. Use **Score [research] → Save draft as score...** with a new filename in your personal work directory. Reopen that saved `.fmscore`, seek to representative frames, then export a frame or sequence review bundle.

An edited continuation is recorded as a deliberate manual child. The original parent's score and any typed mutation/morph proof remain bound to that exact parent; they are not relabelled as a proof of the edited child. The new folder carries immutable parent snapshots and their ordered identities. Keep those companion files and its `sources` directory with the child score.

The bounded manual chain allows at most eight ancestors. An unchanged adopted copy, a child identical to an ancestor, or a ninth continuation is refused. To preserve an unchanged work, retain its original bundle. Choose a fresh destination for a new work; the writer does not overwrite original files or silently combine unrelated source provenance.

## Compose a new temporal work

Load a source through the ordinary application controls, or choose **Renaissance [candidate] → Generate normalized source...**. Then choose **Renaissance [candidate] → Temporal corruption compositions [Draft/HOLD]**. The six explicit starting compositions are `excitable-glass`, `memory-erosion`, `refractory-orchard`, `reconstruction-front`, `bitplane-tide` and `raster-relapse`.

These compositions provide editable operator stacks. Select their operators and adjust the ordinary typed controls. State is driven by exact semantic ticks; preview rate controls affect presentation speed.

Choose **Score [research] → Begin 96-frame draft from current stack**. Use the **Timeline** menu to step one frame, seek ten frames or reset to zero. At the intended exact frame, capture a **morph key** or **hold key**. The score validates topology and captured locks before accepting an edit. Use **Set draft duration...** when the composition needs a different declared duration.

Source changes and history resets are explicit controls: **Capture source cut / carry history**, **Capture source cut / reset history**, **Reset selected operator at current frame**, and **Reset all history at current frame**. They create timeline cues rather than relying on playback speed or a hidden wall clock. Changes must satisfy the existing source dimensions and score contracts.

Use **Preview draft** to inspect the complete temporal result, then Close to return to its editor. Save the draft to a new score in your personal work directory. If a control rejects a draft, read its status before changing the composition; there is no automatic quality or memory reduction.

## Analyze and compare

**Analyze/resume** evaluates every exact frame using a separate replay cursor. The displayed frame can still be sought independently. Each timer event completes one canonical frame; a costly frame may delay the message loop, and cancellation is checked between completed frames.

Choose **Stop**, press Esc while analysis is running, or use **Score [research] → Temporal measurements and comparison → Pause analysis after current frame** to pause. Analyze/resume continues from the next required frame. **Clear disposable analysis** releases that analysis and its contact cache without modifying the score.

The inspector reports metric availability, sample counts, progress and conservative CPU payload estimates. A lag-dependent metric is unavailable until its required history exists. Choose recurrence lag 1, 2, 4 or 8 and a damage/change threshold of 4, 8, 16 or 32 through **Temporal measurements and comparison**. Changing these controls clears the previous analysis because it would describe different measurements.

| Measurement | Interpretation and useful limit |
| --- | --- |
| Motion energy and changed occupancy | RGB change from the previous exact frame, measured by magnitude and affected area. Neither indicates artistic quality. |
| Damage occupancy, persistence and recovery | Difference from the first analyzed frame, persistence of changed regions and return toward that reference. |
| Propagation | Newly changed pixels touching earlier damage through a four-neighbour boundary; diagonal contact alone does not count. |
| Recurrence | Luminance agreement at the chosen exact lag. A stationary image scores highly, and equal-luminance colour changes can remain invisible to this measure. |
| Colour drift and alpha motion | RGB movement from the reference and separate alpha change. RGB beneath zero alpha remains measurable. |
| Structural survival | Survival of signed reference edges at their original positions. A reference without qualifying edges makes this metric unavailable. |
| Instability and phase delta | Change in motion energy and jumps in changed-area occupancy. These are interpretable numerical events, not aesthetic judgements. |

**Strip** shows up to twelve progressively collected timeline thumbnails. Its labels name their exact sampled ticks. It is a presentation view; it does not replace a canonical frame or pretend to show every frame. Toggle Strip off to inspect and pin a selected exact frame. **Pin A** retains a bounded thumbnail of that current result, and **A/B** compares it with the current result as you seek.

Use **Save score-bound measurements...** to write a new JSON file outside the evaluator directory. The report binds the full score identity and includes completion, per-metric availability and CPU payload bounds. A partial report remains explicitly partial. Clear or replace these disposable measurements freely while preserving authoritative scores, source identities and lineage files.

## Export, reopen and recover

In score playback choose **Score [research] → Export current frame review bundle...** or **Export score sequence review bundle...**. Exports use canonical CPU pixels and include identified sources, score records and exact receipts. Contact strips, A/B thumbnails and D3D presentation do not replace exported pixels.

Keep the entire exported bundle. Reopen its score through the same Open authored score command and seek representative exact frames. A manual review bundle retains the original ordered parent snapshots/proofs as well as its child score.

Esc cancels a long export between complete frames. An interrupted bundle can contain validated completed frames without a final completion manifest. Resume it with the same score and the same declared begin/end range. A stale `.part` reservation is refused rather than guessed away. Inspect or preserve such failed evidence before choosing another output directory; do not delete unknown temporary contents merely to obtain a successful verification.

For a personal score with 96 frames, the matching command route is:

```powershell
$work = Join-Path $env:USERPROFILE 'Documents\FAULTMINE-works\my-piece'
.\FAULTMINE-score.exe inspect --score "$work\piece.fmscore"
.\FAULTMINE-score.exe render --score "$work\piece.fmscore" --out "$work\review-0-95" --begin 0 --end 96 --resume
.\FAULTMINE-score.exe render --score "$work\piece.fmscore" --out "$work\review-0-95" --begin 0 --end 96 --verify
```

Run these commands from the evaluator directory, while keeping the personal score and export outside it. `--end` is exclusive. For another duration or a still export, use the exact original export range; changing its range changes the review plan. `--verify` checks an existing matching bundle without changing it. Package verification and a personal bundle's verification are separate checks.

## Bounds and owner review

Score playback preserves exact ticks and source identities. Temporal analysis has its own declared 64 MiB memory ceiling and at most eight recurrence-lag frames; the native combined cursor/analysis/presentation CPU payload admission is 512 MiB. The inspector reports retained, working and combined estimates. These estimates do not claim to include GPU allocations, OS memory or every allocator bookkeeping byte. The original operator history limits and existing replay work/tick limits remain in force.

Automated native controls test real Windows commands, timeline operations, editing, saving, reopening, analysis and exact exports. Research score playback fits its image, contact strip and A/B view inside the canvas above and beside the actual controls. Closing playback restores the ordinary editor's existing viewport behavior.

Where the native self-test records a `temporal-native-*.bmp` window capture, it uses Win32 PrintWindow and records an explicit success or unavailable result. A window capture can show controls even when PrintWindow omits D3D artwork, so its canvas must be inspected. A separate file ending `-gpu.bmp` records the actual D3D backbuffer before presentation; it contains no composited Win32 controls. These images establish presentation evidence. Canonical replay is established by exact CPU comparisons and receipts.

On the physical owner machine, assess readability, control discoverability, pause/seek responsiveness, motion over substantial sequences and whether the selected dynamics are useful for authoring. Record the source revision, machine, work and frame range when reporting a problem. Physical performance and artistic selection are not certified by numerical descriptors or hosted CI. Keep this candidate Draft/HOLD until the owner review and explicit admission requirements are satisfied.
