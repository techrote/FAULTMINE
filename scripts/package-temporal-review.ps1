param([string]$OutputDir = 'artifacts')
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$parentStage = Join-Path $repo "$OutputDir/FAULTMINE-FAULT-RENAISSANCE-001-win64-review"
$package = Join-Path $repo "$OutputDir/FAULTMINE-TEMPORAL-CORRUPTION-002-win64-review"
if (-not (Test-Path "$parentStage/FAULTMINE-temporal.exe")) { throw 'Build the current-source Renaissance stage, including the temporal executable, first.' }
if (Test-Path $package) { throw 'Temporal review staging directory already exists.' }
$head = (& git -C $repo rev-parse HEAD).Trim()
$tree = (& git -C $repo rev-parse 'HEAD^{tree}').Trim()
$prior = Get-Content "$parentStage/SOURCE-PROVENANCE.json" -Raw | ConvertFrom-Json
if ($prior.source_commit -cne $head -or $prior.source_tree -cne $tree) { throw 'Prior staging source differs from the exact checked-out candidate. An earlier donor ZIP cannot substitute.' }
Copy-Item $parentStage $package -Recurse
$qualification = Join-Path $package 'qualification'
Move-Item "$package/PACKAGE-FILES.json" "$qualification/renaissance-stage-files.json"
Move-Item "$package/SOURCE-PROVENANCE.json" "$qualification/renaissance-stage-source.json"
$temporal = Join-Path $package 'temporal'
$executable = Join-Path $package 'FAULTMINE-temporal.exe'
function Invoke-Temporal([string[]]$Arguments, [string]$Receipt) {
    & $executable @Arguments | Tee-Object -FilePath (Join-Path $qualification $Receipt)
    if ($LASTEXITCODE -ne 0) { throw "Temporal workflow failed: $Arguments" }
}
Invoke-Temporal @('--out',$temporal,'--edition','2','--stop-after','5') 'temporal-interruption.txt'
if ((Test-Path "$temporal/campaign.json") -or @(Get-ChildItem "$temporal/01-vault-ignition/frames" -Filter '*.receipt.json').Count -ne 5) {
    throw 'Interrupted temporal campaign did not retain exactly five complete frames without a completion claim.'
}
Invoke-Temporal @('--out',$temporal,'--edition','2','--resume') 'temporal-resume.txt'
Invoke-Temporal @('--out',$temporal,'--edition','2','--verify') 'temporal-replay.txt'
Invoke-Temporal @('--out',$temporal,'--edition','2','--benchmark') 'temporal-cpu-benchmark.json'
& python (Join-Path $repo 'scripts/verify-temporal-review.py') $temporal --report "$qualification/temporal-independent-verification.json"
if ($LASTEXITCODE -ne 0) { throw 'Independent temporal inspection failed.' }
& python (Join-Path $repo 'scripts/temporal-contact-preview.py') $temporal --out "$package/temporal-previews"
if ($LASTEXITCODE -ne 0) { throw 'Temporal exact-frame contact creation failed.' }
$exhibition = Join-Path $package 'exhibition'
$photoRelative = 'docs/audits/temporal-corruption-002/sources/nasa-earthrise-as11-44-6550.bmp'
$photo = Join-Path $repo $photoRelative
$exhibitionExe = Join-Path $package 'FAULTMINE-temporal-exhibition.exe'
function Invoke-Exhibition([string[]]$Arguments, [string]$Receipt) {
    & $exhibitionExe --campaign $temporal --photo $photo --out $exhibition @Arguments | Tee-Object -FilePath (Join-Path $qualification $Receipt)
    if ($LASTEXITCODE -ne 0) { throw "Exhibition workflow failed: $Arguments" }
}
Invoke-Exhibition @('--stop-after','5') 'exhibition-interruption.txt'
if ((Test-Path "$exhibition/exhibition.json") -or @(Get-ChildItem "$exhibition/01-vault-ignition-extended/frames" -Filter '*.receipt.json').Count -ne 5) {
    throw 'Interrupted exhibition did not retain exactly five complete frames without a completion claim.'
}
Invoke-Exhibition @('--resume') 'exhibition-resume.txt'
Invoke-Exhibition @('--verify') 'exhibition-replay.txt'
& python (Join-Path $repo 'scripts/verify-temporal-exhibition.py') $exhibition --campaign $temporal --report "$qualification/exhibition-independent-verification.json"
if ($LASTEXITCODE -ne 0) { throw 'Independent exhibition inspection failed.' }
foreach ($work in @('02-vault-attrition-extended','05-photograph-ignition','07-photograph-reconstruction')) {
    & python (Join-Path $repo 'scripts/temporal-motion-preview.py') "$exhibition/$work" --out "$package/motion-previews/$work.png" --fps 10
    if ($LASTEXITCODE -ne 0) { throw "Lossless motion presentation roundtrip failed: $work" }
}
$exploration = Join-Path $package 'exploration'
& python -B (Join-Path $repo 'scripts/run-temporal-exploration.py') --tools $package --out $exploration --source $photo --anchor "$temporal/01-vault-ignition/key-02.fmgenome" --origin-score "$temporal/01-vault-ignition/piece.fmscore" --source-revision $head
if ($LASTEXITCODE -ne 0) { throw 'Fresh bounded temporal exploration and ordered morph reproduction failed.' }
& python -B (Join-Path $repo 'tests/test_temporal_exploration_readonly.py') --tools $package --root $exploration --report "$qualification/temporal-exploration-readonly.json"
if ($LASTEXITCODE -ne 0) { throw 'Actual exploration read-only and missing-asset regression failed.' }
& python (Join-Path $repo 'scripts/curate-temporal-gallery.py') $package --selection (Join-Path $repo 'docs/audits/temporal-corruption-002/selection.json')
if ($LASTEXITCODE -ne 0) { throw 'Curated exact-frame review desk failed.' }
foreach ($file in @(Get-ChildItem (Join-Path $repo $OutputDir) -File | Where-Object { $_.Name -match '^temporal-tools-.*\.json$' })) {
    Copy-Item $file.FullName $qualification
}
$audit = Join-Path $package 'docs/audits/temporal-corruption-002'
New-Item -ItemType Directory -Force -Path $audit | Out-Null
if (Test-Path (Join-Path $repo 'docs/audits/temporal-corruption-002')) {
    Copy-Item (Join-Path $repo 'docs/audits/temporal-corruption-002/*') $audit -Recurse -Force
}
foreach ($file in @(Get-ChildItem (Join-Path $repo $OutputDir) -File | Where-Object { $_.Name -match '^temporal-(exhibition-.*\.json|verifier-.*\.json|inventory-tests\.json|long-paths\.json|native-.*\.bmp|cpu-platform\.json)$' })) {
    Copy-Item $file.FullName $qualification
}
$independent = Join-Path $package 'independent-verifiers'
New-Item -ItemType Directory -Path $independent | Out-Null
foreach ($name in @('verify-research-review.py','verify-temporal-review.py','verify-temporal-exhibition.py','verify-renaissance-foundry.py','run-temporal-exploration.py')) {
    Copy-Item (Join-Path $repo "scripts/$name") $independent
}
[ordered]@{
    mission='TEMPORAL-CORRUPTION-RENAISSANCE-002'; disposition='Experimental/Draft/HOLD'
    accepted_base='acb46e8c6f0c112dba41185b1e386c9f0e7d7db0'
    donor_74='ef55d275871ffd3daffe029f35a50d4a9304784b'
    donor_75='5fbc421123c43831d1df30c457c33dde81ed3dba'
    source_commit=$head; source_tree=$tree; workflow_run=$env:GITHUB_RUN_ID
    workflow_attempt=$env:GITHUB_RUN_ATTEMPT; canonical_authority='CPU'
    retained_history_contract='8 images and 64 MiB per operator; 256 MiB aggregate'
    new_working_set_contract='512 MiB including retained and working pixel buffers; explicit postprocessing bounds'
    campaign_edition=2; exhibition_version=1; exhibition_frames=1600
    exploration_version=1; exploration_campaigns=2; exploration_candidates_per_campaign=24
    exploration_morph_frames=192; total_new_sequence_frames=3712; selected_primary_works=15
    physical_owner_acceptance=$false; production_admission=$false
} | ConvertTo-Json | Set-Content "$package/SOURCE-PROVENANCE.json" -Encoding utf8
@'
@echo off
setlocal
cd /d "%~dp0"
start "" "SELECTED-WORKS.html"
start "" "FAULTMINE.exe"
echo Open Score controls, then Open score and choose temporal\WORK\piece.fmscore, exhibition\WORK\piece.fmscore or exploration\WORK\piece.fmscore.
echo Use Renaissance - Temporal corruption compositions for a new structural and temporal stack.
echo Score controls expose exact frame, pause/step, analysis, contact strip and A/B.
echo After editing a key, choose Preview draft before analysis. Save personal work outside this evaluator folder.
echo The HTML player is an offline review aid; the native CPU score remains authoritative.
echo Experimental / Draft / HOLD. Physical owner review and admission remain open.
'@ | Set-Content "$package/START-TEMPORAL.cmd" -Encoding ascii
@'
@echo off
setlocal
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0VERIFY-INVENTORY.ps1"
if errorlevel 1 goto failed
FAULTMINE-temporal.exe --out temporal --edition 2 --verify
if errorlevel 1 goto failed
FAULTMINE-temporal-exhibition.exe --campaign temporal --photo docs\audits\temporal-corruption-002\sources\nasa-earthrise-as11-44-6550.bmp --out exhibition --verify
if errorlevel 1 goto failed
FAULTMINE-explore.exe verify --out exploration\campaign --workers 1 --memory-mib 128 --max-output-mib 48 --max-work-mpix 512
if errorlevel 1 goto failed
FAULTMINE-explore.exe verify --out exploration\campaign-corrected-map --workers 1 --memory-mib 128 --max-output-mib 48 --max-work-mpix 512
if errorlevel 1 goto failed
FAULTMINE-score.exe render --score exploration\01-bitplane-threshold-morph\piece.fmscore --out exploration\01-bitplane-threshold-morph --begin 0 --end 96 --max-output-mib 64 --verify
if errorlevel 1 goto failed
FAULTMINE-score.exe render --score exploration\02-boundary-clamp-morph\piece.fmscore --out exploration\02-boundary-clamp-morph --begin 0 --end 96 --max-output-mib 64 --verify
if errorlevel 1 goto failed
FAULTMINE-foundry.exe --out review --count 48 --frames 16 --verify
if errorlevel 1 goto failed
FAULTMINE-explore.exe verify --out extended\campaign
if errorlevel 1 goto failed
FAULTMINE-score.exe render --score extended\excavation\piece.fmscore --out extended\excavation --verify
if errorlevel 1 goto failed
FAULTMINE-score.exe render --score extended\morph\piece.fmscore --out extended\morph --verify
if errorlevel 1 goto failed
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0VERIFY-INVENTORY.ps1"
if errorlevel 1 goto failed
echo All inventory and canonical CPU replay gates passed without rewriting the bundle.
pause
exit /b 0
:failed
echo Verification failed. Preserve the output for investigation.
pause
exit /b 1
'@ | Set-Content "$package/VERIFY-TEMPORAL.cmd" -Encoding ascii
Copy-Item -LiteralPath (Join-Path $repo 'scripts/verify-temporal-inventory.ps1') -Destination "$package/VERIFY-INVENTORY.ps1"
@'
FAULTMINE — Temporal Corruption Renaissance 002
Experimental / Draft / HOLD — exact-source Windows evaluation candidate

Extract the entire directory. START-TEMPORAL.cmd opens the native application
and the offline review desk. The executable has no Python or network dependency.
The normal v1 editor, project format, operators and historical148-item foundry
remain available. The new operators require deliberate research selection.

Ordinary creative workflow:
1. Open a retained work through Score [research] > Open authored score...
   and select temporal/WORK/piece.fmscore or exhibition/WORK/piece.fmscore.
   Play, pause, exact-step and scrub; backward seeks honestly replay state.
2. Choose Edit draft (or Continue score as editable manual draft). The editor
   selects the existing key at or immediately before the displayed frame.
3. Edit a typed operator parameter and apply it, then choose Score [research]
   > Replace existing key at current frame.
4. Choose Score [research] > Preview draft. This reconstructs complete score
   history and exposes Analyze/resume, Strip, Pin A and A/B. Stop/Esc pauses
   analysis after a complete frame; Analyze/resume continues it exactly.
5. Close playback to return to editing. Save draft as score... to a new file
   in a personal folder OUTSIDE this inventoried evaluator directory.
6. Reopen the saved .fmscore, seek and export an exact frame/sequence review
   bundle. Original parent snapshots/proofs stay with their original scores.

For a new composition, load an image or Generate normalized source, then use
Renaissance [candidate] > Temporal corruption compositions [Draft/HOLD].
Begin a 96-frame draft, seek exact ticks with the Timeline menu, capture morph
or hold keys and explicit source/reset cues, then Preview draft before analysis.
The full native walkthrough is in docs/OWNER_TEMPORAL_STUDIO.md.

The initial stack project is editable, but it is not a frozen historical score
frame. A sequence's .fmscore, source bank and retained trajectory are its replay
authority. Keep them together. Work on a separate copy for personal experiments.
Playback cadence changes presentation only. CPU pixels and explicit ticks define
the work; D3D11 and the offline HTML pages present it.

VERIFY-TEMPORAL.cmd checks the complete inventory and freshly replays all new
studies plus preserved foundry and earlier campaign/score evidence without
rewriting them. It requires only Windows components and the included binaries.
The independent Python inspection receipts are already in qualification; their
read-only source programs are included in independent-verifiers for inspection.
All CPU benchmark trials are retained there; these timings are separate from
GPU presentation or physical owner responsiveness measurements.

The full candidate set includes experiments and negative controls. Consult
docs/audits/temporal-corruption-002 for the selection trail and known weaknesses.
Descriptor values characterize dynamics; they do not certify aesthetic quality.
Fifteen primary works are selected from thirty-two complete sequences (3712
canonical frames). Two additional directional search requests retain the same
24 candidate genomes under original and corrected archive ranges. Their two
96-frame ordered morphs are a matched lineage/control comparison; they are not
counted as additional primary selections. The original empty archive, duplicates
and limited endpoint changes remain visible in the search receipts and audit.

SOURCE-PROVENANCE.json identifies this exact source commit/tree and CI run.
PACKAGE-FILES.json binds every staged file except itself. Compare the downloaded
archive against its external CI digest for independent custody.

Still required from the physical owner: inspect motion at comfortable cadence,
edit/save/reopen a personal score, exercise cancel/resume and still/sequence
export, assess native responsiveness and select works. CI exercises native
controls automatically; it cannot supply physical visual or artistic acceptance.
No merge, production-default promotion or release admission is implied.
'@ | Set-Content "$package/READ-ME-FIRST.txt" -Encoding utf8
Copy-Item "$package/READ-ME-FIRST.txt" "$package/START-HERE.txt" -Force
function Get-TemporalInventory([string]$Root) {
    $rootPath = (Get-Item $Root).FullName
    @(Get-ChildItem -LiteralPath $rootPath -Recurse -Force -File |
        Where-Object { $_.FullName -ne (Join-Path $rootPath 'PACKAGE-FILES.json') } |
        Sort-Object FullName | ForEach-Object {
            [ordered]@{ path=$_.FullName.Substring($rootPath.Length+1).Replace('\','/'); bytes=$_.Length; sha256=(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant() }
        })
}
[ordered]@{ manifest_version=1; source_commit=$head; files=@(Get-TemporalInventory $package) } |
    ConvertTo-Json -Depth 4 | Set-Content "$package/PACKAGE-FILES.json" -Encoding utf8
$archive = "$package.zip"
if (Test-Path $archive) { throw 'Temporal review ZIP already exists.' }
Compress-Archive -Path $package -DestinationPath $archive -CompressionLevel Optimal
$check = Join-Path ([IO.Path]::GetTempPath()) ('FAULTMINE-temporal-check-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $check | Out-Null
try {
    Expand-Archive -Path $archive -DestinationPath $check
    $extracted = Join-Path $check (Split-Path $package -Leaf)
    & "$extracted/VERIFY-INVENTORY.ps1"
    # Exercise the exact Windows PowerShell host used by VERIFY-TEMPORAL.cmd,
    # including the intentionally long fresh-extraction root.
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$extracted/VERIFY-INVENTORY.ps1"
    if ($LASTEXITCODE -ne 0) { throw 'Shipped Windows PowerShell inventory route failed on the fresh extraction.' }
    $source = Get-Content "$extracted/SOURCE-PROVENANCE.json" -Raw | ConvertFrom-Json
    if ($source.source_commit -cne $head -or $source.source_tree -cne $tree -or $source.physical_owner_acceptance -ne $false -or $source.production_admission -ne $false) {
        throw 'Freshly extracted temporal source provenance differs.'
    }
    & "$extracted/FAULTMINE-temporal.exe" --out "$extracted/temporal" --edition 2 --verify
    if ($LASTEXITCODE -ne 0) { throw 'Fresh temporal ZIP canonical replay failed.' }
    & "$extracted/FAULTMINE-foundry.exe" --out "$extracted/review" --count 48 --frames 16 --verify
    if ($LASTEXITCODE -ne 0) { throw 'Preserved148-item historical replay from temporal ZIP failed.' }
    & python (Join-Path $repo 'scripts/verify-temporal-review.py') "$extracted/temporal" --report (Join-Path $repo "$OutputDir/temporal-extracted-verification.json")
    if ($LASTEXITCODE -ne 0) { throw 'Independent fresh-extraction temporal verification failed.' }
    & "$extracted/FAULTMINE-temporal-exhibition.exe" --campaign "$extracted/temporal" --photo (Join-Path $extracted $photoRelative) --out "$extracted/exhibition" --verify
    if ($LASTEXITCODE -ne 0) { throw 'Fresh temporal exhibition ZIP canonical replay failed.' }
    & python (Join-Path $repo 'scripts/verify-temporal-exhibition.py') "$extracted/exhibition" --campaign "$extracted/temporal" --report (Join-Path $repo "$OutputDir/exhibition-extracted-verification.json")
    if ($LASTEXITCODE -ne 0) { throw 'Independent fresh-extraction exhibition verification failed.' }
    & python -B (Join-Path $repo 'scripts/run-temporal-exploration.py') --tools $extracted --out "$extracted/exploration" --phase verify --report (Join-Path $repo "$OutputDir/exploration-extracted-verification.json")
    if ($LASTEXITCODE -ne 0) { throw 'Fresh-extraction exploration native/independent read-only replay failed.' }
    & "$extracted/VERIFY-INVENTORY.ps1"
    Write-Output 'Freshly extracted temporal package: exact inventory, source/tree,3712 CPU frames,two24-candidate searches and148 historical items verified without changing evidence.'
} finally {
    Remove-Item $check -Recurse -Force -ErrorAction SilentlyContinue
}
Get-FileHash $archive -Algorithm SHA256 | Format-List
Write-Output $archive
