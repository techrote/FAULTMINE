# FAULT-RENAISSANCE-DELIVERY-CLOSURE-001

**Disposition: Draft/HOLD. No mainline merge or owner physical acceptance.**

## Custody and failure

- Accepted main: `acb46e8c6f0c112dba41185b1e386c9f0e7d7db0`.
- Earlier qualified Renaissance: `6baad28a46b9b41c6b4883307cec2c26c16453ed`, [run 46552179531](https://github.com/techrote/FAULTMINE/actions/runs/46552179531); historical only.
- Recovered extended head: `ef55d275871ffd3daffe029f35a50d4a9304784b`, parent [PR #74](https://github.com/techrote/FAULTMINE/pull/74). The parent PR and main are untouched.
- [Failed run 46572916074](https://github.com/techrote/FAULTMINE/actions/runs/46572916074/job/142388176253) reached Debug build/test/render/window, Release build, and both native score/campaign control self-tests. Debug research CLI qualification failed with 102 checks, 119 commands, 8.766 seconds; later Release and delivery steps were skipped.
- Independently downloaded [diagnostics artifact 15451301008](https://github.com/techrote/FAULTMINE/actions/runs/46572916074/artifacts/15451301008). The only failed check was `campaign_changed_source`; exit 2, stderr `FAULTMINE-explore: research output differs: ...\\source.provenance.json`. File-preservation assertion had already succeeded. This is evidence of rejection at the wrong boundary, not acceptance of changed source content.

## Corrective implementation

The resume/verify path decodes the retained canonical bitmap, reconstructs and validates the checkpoint, checks the normalized source against the immutable request, and only then verifies the separate source provenance record and any generated-source recipe. Missing retained source has a stable diagnostic. Existing exact comparison, bounded decoding, recipe replay, plan verification, fresh CPU receipt checks and writer-lease cleanup are preserved. No golden or schema changes.

Extended regression cases preserve the original changed-pixel expectation, check verify as well as resume, restore a damaged interrupted campaign and compare its complete bytes against serial execution, move the source out and back, verify a relocated whole bundle, reject incorrect provenance identity and exercise equivalent normalized inputs (PNG/BMP via Windows WIC, relocated BMP in portable mode). They retain existing interruption, re-sealed observation, immutable request and no-write tests.

The independent Python verifier additionally binds the campaign's source ledger and optional generated recipe, and score trajectory bytes to the plan, manifest, complete score and ordered parent/key identities. It does not claim to independently regenerate the mutation algorithm; the actual native verifier must perform that semantic replay. End-to-end trajectory tests generate, interrupt, resume, freshly replay and reject altered sidecars for excavation and morph.

## Evaluator changes

The existing Windows packaging path now generates a real 12-candidate campaign (interrupted after 3 and resumed), and two 12-frame/four-key authored scores (excavation and rational morph, interrupted and resumed). The shipped output directories contain the ordinary projects, normalized sources, complete definitions, provenance, canonical CPU pixels and navigators. Retain historical score-temporal-lab sources, frame receipts and selected images; preserve previous curatorial decisions.

The final package script runs independent Python inspection plus native replay for each extended example, includes hosted Windows receipts, writes a path/size/SHA-256 inventory of all staged files except the inventory itself, and compares the inventory against a clean extracted ZIP. Replay of the original 148-item foundry and both extended score examples/campaign is required with the extracted executable. The owner launcher now propagates failed verification exit status; no Python or developer toolchain is required to use the delivered examples. External CI artifact digest and archive inspection are still separate custody gates.

## Qualification boundary

Exact-head Windows Debug/Release, native and research CLI workflows, historic performance gates, original foundry generation/resume/replay, independent inspection and clean extracted execution remain mandatory. Portable CMake Release and fully instrumented ASan/UBSan CPU/model plus research CLI jobs are added to the same PR workflow.

At authoring time these corrective commits have not yet completed hosted CI. This document does not declare them qualified. Consult the successor PR's current head and Actions receipts; a prior run is not transferable. The chat execution environment has no GitHub DNS access for a local checkout and no Windows runtime; repository reads/writes and hosted qualification use the authorised GitHub integration.

## Performance and artistic boundaries

The inherited source hashing change is retained, including the one-shot SHA-256 oracle, block-boundary and source-dimension/alpha checks. Prior Linux observations are in [source hash memory](../../RAG_SOURCE_IDENTITY_MEMORY.md), [campaign benchmark](campaign-benchmark.json), [wave2 curation](WAVE2_MACRO_CURATION.md) and [score temporal lab](../../../examples/renaissance/score-temporal-lab/README.md). They are not new owner-machine benchmarks. No speculative native optimisation or GPU authority migration was undertaken in this correction.

Owner tour: inspect original foundry macros and sequences; open `extended/campaign/OPEN-EXPLORATION.html` and compare parent/candidate; open both `extended/*/OPEN-SCORE.html` players and their `piece.fmscore` in the native score editor. Compare original carry/reset examples. Work on copied complete bundles. Run `VERIFY-REVIEW.cmd` on the untouched extracted package. Physical window interaction, motion cadence, responsiveness and aesthetic admission remain owner decisions. Do not label earlier packages as the extended evaluator.
