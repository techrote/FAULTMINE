param([string]$OutputDir = 'artifacts', [string]$ReviewDir = 'artifacts/renaissance-review')
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$package = Join-Path $repo "$OutputDir/FAULTMINE-FAULT-RENAISSANCE-001-win64-review"
$base = Join-Path $repo "$OutputDir/stage/FAULTMINE-1.0.0-win64"
if (-not (Test-Path "$base/FAULTMINE-foundry.exe")) { throw 'Build the normal portable package first.' }
if (Test-Path $package) { throw 'Research review staging directory already exists.' }
Copy-Item $base $package -Recurse
Copy-Item (Join-Path $repo $ReviewDir) (Join-Path $package 'review') -Recurse
$head = (& git -C $repo rev-parse HEAD).Trim()
$tree = (& git -C $repo rev-parse 'HEAD^{tree}').Trim()
@{ mission='FAULT-RENAISSANCE-001'; disposition='Draft/HOLD'; accepted_base='acb46e8c6f0c112dba41185b1e386c9f0e7d7db0'; source_commit=$head; source_tree=$tree; workflow_run=$env:GITHUB_RUN_ID; runtime_base_version='1.0.0'; canonical_authority='CPU'; owner_visual_acceptance=$false } | ConvertTo-Json | Set-Content "$package/SOURCE-PROVENANCE.json" -Encoding utf8
@'
@echo off
setlocal
cd /d "%~dp0"
start "" "review\OPEN-REVIEW.html"
start "" "FAULTMINE.exe"
echo In FAULTMINE: Ctrl+Shift+O opens a project under review\macros.
echo All review projects use local source.bmp with normalized identity checks.
echo Draft/HOLD research candidate; owner visual approval is pending.
'@ | Set-Content "$package/START-REVIEW.cmd" -Encoding ascii
@'
@echo off
setlocal
cd /d "%~dp0"
FAULTMINE-foundry.exe --out review --count 48 --frames 16 --verify
if errorlevel 1 echo Review replay failed. Keep the output for investigation.
pause
'@ | Set-Content "$package/VERIFY-REVIEW.cmd" -Encoding ascii
@'
FAULTMINE — FAULT-RENAISSANCE-001 / Windows review candidate / Draft-HOLD

Extract the whole directory. START-REVIEW.cmd opens the offline review desk and native editor.
Start with the six new macros and v1 reference. Watch four short sequences; seek exact frames.
Use the phenotype map and keep favourites manually. Diversity is not aesthetic approval.
Open review/macros/*.fmproj with Ctrl+Shift+O to edit the ordinary operator stack.
The Renaissance menu replaces the stack while retaining the prior lineage specimen.
VERIFY-REVIEW.cmd performs read-only fresh CPU replay; no developer tools required.

All fault rendering is the canonical CPU path. D3D11 displays it. HTML is a review aid.
Binary resources retain the v1.0.0 baseline; this outer package and SOURCE-PROVENANCE.json
identify the research build. It is not a v1.0.0 release or an approved v2 release.

Owner checks: stills, motion cadence, native project edit/save/reopen, still export,
completed/cancelled sequence export, responsiveness and artistic decisions.
Physical Windows visual or performance acceptance is not implied by CI.
'@ | Set-Content "$package/READ-ME-FIRST.txt" -Encoding utf8
$archive = "$package.zip"
if (Test-Path $archive) { throw 'Review ZIP already exists.' }
Compress-Archive -Path $package -DestinationPath $archive -CompressionLevel Optimal
Get-FileHash $archive -Algorithm SHA256 | Format-List
Write-Output $archive
