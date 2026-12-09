# FAULT-RENAISSANCE-001 — cloud qualification record

Date: 2026-12-01. Disposition: **Draft/HOLD pending owner visual evaluation**.

This record describes the exploration workstream's actual executed checks. It is not a claim of physical Windows UI/display acceptance and does not replace the final integrated Windows CI gate.

## Completed checks before executor interruption

| Check | Result | Evidence and scope |
| --- | --- | --- |
| Exploration core contracts | PASS | Direct GCC C++20 build with `-Wall -Wextra -Wconversion -Wsign-conversion -Werror`, linked to integrated core; `renaissance exploration contracts: PASS` |
| End-to-end research contracts | PASS | Direct GCC C++20 build at the same warning level against integrated core/session libraries; `Renaissance end-to-end editor/project/batch/exploration contracts: PASS` |
| Review HTML C++ embedding | PASS | Standalone C++20 compile with `-Wall -Wextra -Wpedantic -Werror` |
| Embedded JavaScript syntax | PASS | Extracted script passed `node --check` |
| Offline review desk, Chromium | PASS | Actual `file://` headless Chromium at 1440×1100 and 390×844; filters, selected/all mining, favourites, map axes/missing temporal data, playback, seeking, inspect-frame and Escape pause |
| UI layout and isolation | PASS | No horizontal overflow at tested widths, zero JS errors, zero external requests; injected script-closing text remained inert |

The browser fixture reused the deterministic temporal test pattern for layout/function checks. It is **not** evidence of the artistic range or canonical identities of the final foundry gallery. The principal's separately inspected generated images supply that evidence.

The exploration suite freezes analytic descriptor values, explicit temporal differences, invalid descriptor/resource handling, transparent map coordinates, order-independent novelty/deduplication/archive coverage, family and directional constraints, topology/root/lock preservation, rational interpolation at full integer endpoints, strict provenance parsing and independent replay/tamper rejection.

The end-to-end suite exercises all twelve new operator defaults through `EditorModel`, all seven ordinary-genome macros including the v1 comparator, canonical genome and project roundtrips, out-of-order explicit frame replay, imported-root provenance, changed-source detection, new temporal genomes in the existing batch miner with serial/parallel/full-resume/stale-cache equality, mask and temporal inheritance, and separately replayed research trajectories.

These runs were against the integrated working tree before final publication, not a claim that a subsequently changed head has already passed. The final source must still execute the same tests in native CI.

## Sanitizer attempt and infrastructure interruption

The requested Debug ASan+UBSan build used `-fsanitize=address,undefined -fno-omit-frame-pointer`. It initially stopped because the shared `/workspace` filesystem was full. The build directory was moved into `/tmp` and symlinked back; compilation then reached approximately 84% without a reported source/compiler defect.

Before the complete suite could run, the executor disconnected with `exec-server transport disconnected; recovery timed out after 45s`, and the environment was explicitly marked unavailable. On recovery, repository source and commits were intact, but `/tmp` build products had been reset and CMake was no longer installed.

An earlier isolated sanitizer invocation hit LeakSanitizer's documented ptrace limitation. Leak checking must be disabled in this hosted environment using `ASAN_OPTIONS=detect_leaks=0`; this does not disable AddressSanitizer or UndefinedBehaviorSanitizer. The intended integrated invocation also uses `UBSAN_OPTIONS=halt_on_error=1`.

**At the interrupted checkpoint no complete sanitizer-suite pass was claimed.** The separate serial recovery run below subsequently completed the full CPU/model qualification. Partial compilation was never relabeled as a pass.

## Completed serial sanitizer recovery

**PASS: all fifteen CPU/core/session suites**, including the added end-to-end research test. The complete executed result list is retained in `asan-ubsan-results.json`.

The recovered environment built all 34 core/session implementation files serially with GCC 14.2.0, C++20, `-O0 -g1 -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -fno-omit-frame-pointer`. All fourteen pre-existing integrated suites then compiled and ran successfully. `ASAN_OPTIONS=detect_leaks=0` handles the hosted ptrace limitation; `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1` makes an undefined-behaviour finding fail the run. There were no ASan or UBSan diagnostics.

The new end-to-end harness's compiler was killed once by shared resource pressure before execution. Retrying **only that harness** with `-g0` reduced debug-info resource use; it passed against the same fully instrumented `-O0 -g1` core/session archive. No sanitizer was disabled and no failed assertion was waived. The fourteen earlier results were retained, not fabricated from the successful retry.

The 15 passing suites are core smoke, session model, memory addressing, representation/bit faults, colour, editor/project, mutation, lineage/crossover, legacy temporal, batch, Renaissance integration, Renaissance structural, Renaissance temporal, Renaissance exploration, and Renaissance end-to-end. The recorded digest of the 34 compiled implementation sources was independently recomputed after the run and matched, binding the retained evidence to unchanged implementation source content across this qualification.

This is host CPU/model qualification. Native Windows builds, WIC/export/package behaviour and owner physical visual acceptance remain separate gates.

## Actual-gallery path regression

The first viewer allowlist rejected dots inside filename components, which unintentionally hid all twelve actual `plates/<type_id>` operator specimens. The corrected rule permits embedded dots while rejecting `.` and `..` components, empty components, backslashes, URL/drive separators, whitespace and encoded traversal characters. It continues to use safe DOM text insertion and relative file links.

A fresh foundry containing **38 actual CPU-rendered specimens** (eight excavations, two frames per sequence) was tested through the corrected header. All **12 operator plates** appeared and loaded at 384×256; every plate's image/genome/project download path existed. The default gallery contained the expected 28 still specimens. Thirteen adversarial paths were rejected without any outside or network request. Desktop 1440×1100 and mobile 390×844 checks found no horizontal overflow or JavaScript errors. Evidence is retained in `viewer-regression.json`, including the exact input manifest/header hashes and all twelve accepted dotted plate paths.

An initial browser process crashed while navigating to the adversarial fixture under shared resource pressure after the real-gallery checks. A fresh low-resource browser run omitted full-page screenshot capture and repeated the complete check successfully. This is functional presentation qualification, not owner artistic acceptance.

## Final bounded foundry CLI qualification

**PASS: seventeen CLI scenarios** using the final rebuilt portable Release foundry and one task-owned fixture: `--count 2 --frames 2`, producing **32 canonical CPU specimens**. The exact executable and CLI/IO/HTML source hashes, commands, exit codes, diagnostics and output identities are retained in `foundry-cli-regression.json`.

Fresh generation rendered all 32 specimens. A complete `--resume` reused 24 validated cached images and regenerated the eight sequence frames, comparing their existing bytes without rewriting them. This sequence replay is intentional in the current streaming implementation; resume is not claimed to avoid every render. Fresh `--verify` rendered all 32 specimens and compared the complete output set read-only. Both operations left every file's bytes and modification timestamp unchanged.

The interruption test deleted four specimen/cache outputs plus the final manifest and review HTML from the owned fixture. Resume restored every original byte, completed the same manifest, and left all surviving files untouched (11 renders, 21 reused images). Changed plan bytes, source recipe bytes, source pixels, cached pixels and requested generation parameters were rejected without rewriting any file. Fresh verification also rejected a changed cached image without modifying it.

Seven resource/argument cases were rejected before creating an output directory: count zero, count above 256, frames below 2, frames above 32, unsigned overflow, a negative frame count and a fractional count. The corrected dotted-component viewer path rule was confirmed in the generated HTML, and all 32 manifest entries had their image, genome, project and cache receipt files present. This check did not touch the principal's review galleries.

## Remaining acceptance boundaries

- Native Windows Debug/Release CI, WIC/file packaging and final artifact qualification must refer to the published integrated head.
- Actual owner Windows interaction, display quality, visual preference and artwork admission remain pending.
- A feature descriptor or novelty selection measures differences; it does not establish artistic quality.
- Browser review UI, screenshots and contact sheets remain presentation products. CPU source/genome/frame identities remain canonical authority.
