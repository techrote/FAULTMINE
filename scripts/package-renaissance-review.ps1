param([string]$OutputDir = 'artifacts', [string]$ReviewDir = 'artifacts/renaissance-review')
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$package = Join-Path $repo "$OutputDir/FAULTMINE-FAULT-RENAISSANCE-001-win64-review"
$base = Join-Path $repo "$OutputDir/stage/FAULTMINE-1.0.0-win64"
if (-not (Test-Path "$base/FAULTMINE-foundry.exe")) { throw 'Build the normal portable package first.' }
if (Test-Path $package) { throw 'Research review staging directory already exists.' }
Copy-Item $base $package -Recurse
Copy-Item (Join-Path $repo $ReviewDir) (Join-Path $package 'review') -Recurse
# The baseline installer intentionally ships Markdown only. Research review
# documents also reference inspected images and machine-readable evidence.
$audit = Join-Path $package 'docs/audits/fault-renaissance-001'
New-Item -ItemType Directory -Force -Path $audit | Out-Null
Copy-Item (Join-Path $repo 'docs/audits/fault-renaissance-001/*') $audit -Recurse -Force
$examples = Join-Path $package 'examples/renaissance'
New-Item -ItemType Directory -Force -Path $examples | Out-Null
Get-ChildItem (Join-Path $repo 'examples/renaissance') -File |
    Where-Object { $_.Extension -in @('.md', '.json', '.png', '.bmp') } |
    Copy-Item -Destination $examples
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
Inspected contact sheets and explicit review choices are in docs/audits/fault-renaissance-001.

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
$check = Join-Path ([IO.Path]::GetTempPath()) ('FAULTMINE-review-check-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $check | Out-Null
try {
    Expand-Archive -Path $archive -DestinationPath $check
    $extracted = Join-Path $check (Split-Path $package -Leaf)
    foreach ($required in @('START-REVIEW.cmd', 'VERIFY-REVIEW.cmd', 'SOURCE-PROVENANCE.json',
        'review/OPEN-REVIEW.html', 'docs/audits/fault-renaissance-001/canonical-contact.png',
        'docs/audits/fault-renaissance-001/novelty-contact.png',
        'docs/audits/fault-renaissance-001/principal-review.json',
        'examples/renaissance/temporal-performance.json')) {
        if (-not (Test-Path (Join-Path $extracted $required))) { throw "Review ZIP is missing $required" }
    }
    $provenance = Get-Content (Join-Path $extracted 'SOURCE-PROVENANCE.json') -Raw | ConvertFrom-Json
    if ($provenance.source_commit -ne $head -or $provenance.source_tree -ne $tree -or $provenance.owner_visual_acceptance -ne $false) {
        throw 'Extracted review source provenance or unresolved owner acceptance differs.'
    }
    & (Join-Path $extracted 'FAULTMINE-foundry.exe') --out (Join-Path $extracted 'review') --count 48 --frames 16 --verify
    if ($LASTEXITCODE -ne 0) { throw 'Fresh CPU replay from the extracted review ZIP failed.' }
    Write-Output 'Extracted Renaissance review package verification passed.'
}
finally {
    Remove-Item $check -Recurse -Force -ErrorAction SilentlyContinue
}
Get-FileHash $archive -Algorithm SHA256 | Format-List
Write-Output $archive
