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

**No complete sanitizer-suite pass is claimed by this checkpoint.** The serial low-memory recovery run is a separate gate; record its actual result below when executed. Do not relabel partial compilation as a test pass.

## Remaining acceptance boundaries

- Native Windows Debug/Release CI, WIC/file packaging and final artifact qualification must refer to the published integrated head.
- Actual owner Windows interaction, display quality, visual preference and artwork admission remain pending.
- A feature descriptor or novelty selection measures differences; it does not establish artistic quality.
- Browser review UI, screenshots and contact sheets remain presentation products. CPU source/genome/frame identities remain canonical authority.
