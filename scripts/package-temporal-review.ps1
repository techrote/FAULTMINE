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
foreach ($file in @(Get-ChildItem (Join-Path $repo $OutputDir) -File | Where-Object { $_.Name -match '^temporal-tools-.*\.json$' })) {
    Copy-Item $file.FullName $qualification
}
$audit = Join-Path $package 'docs/audits/temporal-corruption-002'
New-Item -ItemType Directory -Force -Path $audit | Out-Null
if (Test-Path (Join-Path $repo 'docs/audits/temporal-corruption-002')) {
    Copy-Item (Join-Path $repo 'docs/audits/temporal-corruption-002/*') $audit -Recurse -Force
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
    campaign_edition=2; physical_owner_acceptance=$false; production_admission=$false
} | ConvertTo-Json | Set-Content "$package/SOURCE-PROVENANCE.json" -Encoding utf8
@'
@echo off
setlocal
cd /d "%~dp0"
start "" "temporal\OPEN-TEMPORAL-STUDIES.html"
start "" "FAULTMINE.exe"
echo Open Score controls, then Open score and choose temporal\WORK\piece.fmscore.
echo Use the Temporal compositions menu for a new structural and temporal stack.
echo Score controls expose exact frame, pause/step, analysis, contact strip and A/B.
echo To edit a retained work, continue it as an editable draft and save a new bundle.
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
FAULTMINE-foundry.exe --out review --count 48 --frames 16 --verify
if errorlevel 1 goto failed
FAULTMINE-explore.exe verify --out extended\campaign
if errorlevel 1 goto failed
FAULTMINE-score.exe render --score extended\excavation\piece.fmscore --out extended\excavation --verify
if errorlevel 1 goto failed
FAULTMINE-score.exe render --score extended\morph\piece.fmscore --out extended\morph --verify
if errorlevel 1 goto failed
echo All inventory and canonical CPU replay gates passed without rewriting the bundle.
pause
exit /b 0
:failed
echo Verification failed. Preserve the output for investigation.
pause
exit /b 1
'@ | Set-Content "$package/VERIFY-TEMPORAL.cmd" -Encoding ascii
@'
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$manifest = Get-Content -LiteralPath (Join-Path $root 'PACKAGE-FILES.json') -Raw | ConvertFrom-Json
$listed = @{}
foreach ($entry in $manifest.files) {
    if ($entry.path -notmatch '^[A-Za-z0-9_. /-]+$' -or $entry.path.StartsWith('/') -or $entry.path.Split('/') -contains '..' -or $listed.ContainsKey($entry.path)) { throw 'Invalid or duplicate package inventory path.' }
    $path = Join-Path $root $entry.path
    $file = Get-Item -LiteralPath $path
    if ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Inventory does not admit linked files.' }
    if ($file.Length -ne $entry.bytes -or (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant() -cne $entry.sha256) { throw "Package file differs: $($entry.path)" }
    $listed.Add($entry.path, $true)
}
$actual = @(Get-ChildItem -LiteralPath $root -Recurse -File | Where-Object { $_.FullName -ne (Join-Path $root 'PACKAGE-FILES.json') })
if ($actual.Count -ne $listed.Count) { throw 'Package contains missing or additional files.' }
Write-Output "Read-only inventory verified: $($listed.Count) files."
'@ | Set-Content "$package/VERIFY-INVENTORY.ps1" -Encoding utf8
@'
FAULTMINE — Temporal Corruption Renaissance 002
Experimental / Draft / HOLD — exact-source Windows evaluation candidate

Extract the entire directory. START-TEMPORAL.cmd opens the native application
and the offline review desk. The executable has no Python or network dependency.
The normal v1 editor, project format, operators and historical148-item foundry
remain available. The new operators require deliberate research selection.

Ordinary creative workflow:
1. Load an image, or open temporal/WORK/stack.fmproj with Ctrl+Shift+O.
2. Choose a Temporal composition. Edit its clocks, masks, fault thresholds,
   direction and recovery parameters in the ordinary typed operator controls.
3. Open the Score controls. Open temporal/WORK/piece.fmscore for a retained work.
   Pause, advance one exact tick, or seek; backward seeks honestly replay state.
4. Continue a retained score as an editable draft. Replace an existing key or
   append a later one, preserving the original score and its retained parents.
5. Start temporal analysis, inspect full-range metrics and twelve exact contacts,
   pin comparison A, and compare another tick. Missing history is explicit.
6. Save a new complete score bundle, reopen it, seek and export exact frames.

The initial stack project is editable, but it is not a frozen historical score
frame. A sequence's .fmscore, source bank and retained trajectory are its replay
authority. Keep them together. Work on a separate copy for personal experiments.
Playback cadence changes presentation only. CPU pixels and explicit ticks define
the work; D3D11 and the offline HTML pages present it.

VERIFY-TEMPORAL.cmd checks the complete inventory and freshly replays all new
studies plus preserved foundry and earlier campaign/score evidence without
rewriting them. It requires only Windows components and the included binaries.
The independent Python inspection receipts are already in qualification.
All CPU benchmark trials are retained there; these timings are separate from
GPU presentation or physical owner responsiveness measurements.

The full candidate set includes experiments and negative controls. Consult
docs/audits/temporal-corruption-002 for the selection trail and known weaknesses.
Descriptor values characterize dynamics; they do not certify aesthetic quality.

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
    @(Get-ChildItem -LiteralPath $rootPath -Recurse -File |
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
    Write-Output 'Freshly extracted temporal package: exact inventory, source/tree,1920 CPU frames and148 historical items verified.'
} finally {
    Remove-Item $check -Recurse -Force -ErrorAction SilentlyContinue
}
Get-FileHash $archive -Algorithm SHA256 | Format-List
Write-Output $archive
