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
# Retain the complete historical temporal studies, including source banks.
Copy-Item (Join-Path $repo 'examples/renaissance/score-temporal-lab') $examples -Recurse
$qualification = Join-Path $package 'qualification'
New-Item -ItemType Directory -Path $qualification | Out-Null
foreach ($file in @(Get-ChildItem (Join-Path $repo $OutputDir) -File |
    Where-Object { $_.Name -match '^(performance\.json|research-tools-.*\.json|.*-ui-.*\.txt|renaissance-(generation|resume|replay)\.txt|renaissance-verification\.json)$' })) {
    Copy-Item $file.FullName $qualification
}
function Invoke-Research([string]$Executable, [string[]]$Arguments) {
    & $Executable @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Extended research workflow failed: $Executable $Arguments" }
}
# Production CLI outputs, not mockups. Deliberately interrupt each first run,
# then resume with the identical retained request and independently replay it.
$campaign = Join-Path $package 'extended/campaign'
$explore = Join-Path $package 'FAULTMINE-explore.exe'
$score = Join-Path $package 'FAULTMINE-score.exe'
Invoke-Research $explore @('start','--out',$campaign,'--pattern','contour-field','--macro','wavelet-tide','--count','12','--epoch','4','--first-ordinal','0','--seed','20261201','--frame','2','--reference-frame','1','--family','all','--workers','2','--stop-after','3')
$partial = Get-Content (Join-Path $campaign 'campaign.json') -Raw | ConvertFrom-Json
if ($partial.complete -or $partial.items.Count -ne 4) { throw 'Extended campaign partial-state receipt differs.' }
Invoke-Research $explore @('resume','--out',$campaign,'--workers','2')
$complete = Get-Content (Join-Path $campaign 'campaign.json') -Raw | ConvertFrom-Json
if (-not $complete.complete -or $complete.items.Count -ne 13) { throw 'Extended campaign completion receipt differs.' }
$source = Join-Path $campaign 'source.bmp'
$anchor = Join-Path $campaign 'specimens/anchor.genome.json'
$toward = Join-Path $campaign 'specimens/00000000.genome.json'
foreach ($kind in @('excavation','morph')) {
    $definition = Join-Path $package "extended/$kind-definition/piece.fmscore"
    $destination = Join-Path $package "extended/$kind"
    $tail = if ($kind -eq 'excavation') { @('--family','structure','--seed','20261201') } else { @('--toward',$toward) }
    Invoke-Research $score (@('trajectory','--out',$definition,'--source',$source,'--genome',$anchor,'--frames','12','--keys','4') + $tail)
    Invoke-Research $score @('render','--score',$definition,'--out',$destination,'--stop-after','3')
    if ((Test-Path (Join-Path $destination 'frames.json')) -or @(Get-ChildItem (Join-Path $destination 'frames') -Filter '*.receipt.json').Count -ne 3) { throw 'Extended score partial-state receipt differs.' }
    Invoke-Research $score @('render','--score',$definition,'--out',$destination,'--resume')
    $frames = Get-Content (Join-Path $destination 'frames.json') -Raw | ConvertFrom-Json
    if ($frames.frames.Count -ne 12 -or $null -eq $frames.trajectory) { throw 'Extended trajectory completion receipt differs.' }
    # The completed export includes its own complete score, source bank and sidecar.
    Remove-Item (Split-Path -Parent $definition) -Recurse
}
$head = (& git -C $repo rev-parse HEAD).Trim()
$tree = (& git -C $repo rev-parse 'HEAD^{tree}').Trim()
@{ mission='FAULT-RENAISSANCE-DELIVERY-CLOSURE-001'; disposition='Draft/HOLD'; accepted_base='acb46e8c6f0c112dba41185b1e386c9f0e7d7db0'; source_commit=$head; source_tree=$tree; workflow_run=$env:GITHUB_RUN_ID; workflow_attempt=$env:GITHUB_RUN_ATTEMPT; runtime_base_version='1.0.0'; canonical_authority='CPU'; owner_visual_acceptance=$false } | ConvertTo-Json | Set-Content "$package/SOURCE-PROVENANCE.json" -Encoding utf8
@'
@echo off
setlocal
cd /d "%~dp0"
start "" "review\OPEN-REVIEW.html"
start "" "FAULTMINE.exe"
echo Extended work: open extended\campaign\OPEN-EXPLORATION.html
echo Scores: extended\excavation\OPEN-SCORE.html and extended\morph\OPEN-SCORE.html
echo In FAULTMINE: Ctrl+Shift+O opens a project under review\macros.
echo All review projects use local source.bmp with normalized identity checks.
echo Draft/HOLD research candidate; owner visual approval is pending.
'@ | Set-Content "$package/START-REVIEW.cmd" -Encoding ascii
@'
@echo off
setlocal
cd /d "%~dp0"
FAULTMINE-foundry.exe --out review --count 48 --frames 16 --verify
if errorlevel 1 goto failed
FAULTMINE-explore.exe verify --out extended\campaign
if errorlevel 1 goto failed
FAULTMINE-score.exe render --score extended\excavation\piece.fmscore --out extended\excavation --verify
if errorlevel 1 goto failed
FAULTMINE-score.exe render --score extended\morph\piece.fmscore --out extended\morph --verify
if errorlevel 1 goto failed
echo All canonical CPU replay gates passed.
pause
exit /b 0
:failed
echo Review replay failed. Keep the output for investigation.
pause
exit /b 1
'@ | Set-Content "$package/VERIFY-REVIEW.cmd" -Encoding ascii
@'
FAULTMINE — Extended Renaissance / Windows review candidate / Draft-HOLD

Extract the whole directory. START-REVIEW.cmd opens the offline review desk and native editor.
Start with the six new macros and v1 reference. Watch four short sequences; seek exact frames.
Use the phenotype map and keep favourites manually. Diversity is not aesthetic approval.
Open review/macros/*.fmproj with Ctrl+Shift+O to edit the ordinary operator stack.
The Renaissance menu replaces the stack while retaining the prior lineage specimen.
Extended campaign: open extended\campaign\OPEN-EXPLORATION.html. Compare anchor and
descendants, inspect their parents and fixed archive, and open a specimen .fmproj in the native editor.
The 12-candidate campaign was interrupted after 3 and resumed. Keep the entire directory together.
Extended scores: open extended\excavation\OPEN-SCORE.html and extended\morph\OPEN-SCORE.html.
Each has 12 real CPU frames, four keys, a retained .fmscore, its trajectory sidecar and local sources.
The first is independent excavation about a retained anchor; the second is a rational ordered-parent
morph. Each follows ordinary score history policy. These are engineering demonstrations, not aesthetic
admission. Open the score in the native Score controls for authoring and playback.
The earlier temporal carry/reset studies are in examples\renaissance\score-temporal-lab.
For personal work, copy the relevant complete project/score/campaign to a separate directory.
VERIFY-REVIEW.cmd performs read-only fresh CPU replay of foundry, campaign and both scores.
No developer tools required. PACKAGE-FILES.json binds every staged file except itself; compare
the archive against the external CI artifact digest for independent custody. Qualification reports
are in qualification; earlier developer curation is distinct from final-head native qualification.
Inspected contact sheets and explicit review choices are in docs/audits/fault-renaissance-001.

All fault rendering is the canonical CPU path. D3D11 displays it. HTML is a review aid.
Binary resources retain the v1.0.0 baseline; this outer package and SOURCE-PROVENANCE.json
identify the research build. It is not a v1.0.0 release or an approved v2 release.

Owner checks: stills, motion cadence, native project edit/save/reopen, still export,
completed/cancelled sequence export, responsiveness and artistic decisions.
Physical Windows visual or performance acceptance is not implied by CI.
'@ | Set-Content "$package/READ-ME-FIRST.txt" -Encoding utf8
Copy-Item "$package/READ-ME-FIRST.txt" "$package/START-HERE.txt"
# Independent standard-library inspection plus native replay. Reports are
# outside the immutable output directories under review.
foreach ($kind in @('campaign','excavation','morph')) {
    $binary = if ($kind -eq 'campaign') { $explore } else { $score }
    $reviewKind = if ($kind -eq 'campaign') { 'campaign' } else { 'score' }
    $directory = Join-Path $package "extended/$kind"
    & python (Join-Path $repo 'scripts/verify-research-review.py') $directory --kind $reviewKind --native $binary --report (Join-Path $qualification "$kind-verification.json")
    if ($LASTEXITCODE -ne 0) { throw "Independent extended $kind inspection failed." }
}
function Get-PackageInventory([string]$Root) {
    $rootPath = (Get-Item $Root).FullName
    @(Get-ChildItem -LiteralPath $rootPath -Recurse -File |
        Where-Object { $_.FullName -ne (Join-Path $rootPath 'PACKAGE-FILES.json') } |
        Sort-Object FullName | ForEach-Object {
            [ordered]@{ path=$_.FullName.Substring($rootPath.Length+1).Replace('\','/'); bytes=$_.Length; sha256=(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant() }
        })
}
[ordered]@{ manifest_version=1; source_commit=$head; files=@(Get-PackageInventory $package) } |
    ConvertTo-Json -Depth 4 | Set-Content "$package/PACKAGE-FILES.json" -Encoding utf8
$archive = "$package.zip"
if (Test-Path $archive) { throw 'Review ZIP already exists.' }
Compress-Archive -Path $package -DestinationPath $archive -CompressionLevel Optimal
$check = Join-Path ([IO.Path]::GetTempPath()) ('FAULTMINE-review-check-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $check | Out-Null
try {
    Expand-Archive -Path $archive -DestinationPath $check
    $extracted = Join-Path $check (Split-Path $package -Leaf)
    foreach ($required in @('START-REVIEW.cmd', 'VERIFY-REVIEW.cmd', 'SOURCE-PROVENANCE.json',
        'START-HERE.txt', 'PACKAGE-FILES.json', 'extended/campaign/OPEN-EXPLORATION.html',
        'extended/excavation/piece.trajectory.json', 'extended/morph/piece.trajectory.json',
        'extended/excavation/OPEN-SCORE.html', 'extended/morph/OPEN-SCORE.html',
        'qualification/campaign-verification.json', 'qualification/excavation-verification.json',
        'qualification/morph-verification.json', 'examples/renaissance/score-temporal-lab/README.md',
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
    $manifest = Get-Content (Join-Path $extracted 'PACKAGE-FILES.json') -Raw | ConvertFrom-Json
    $actual = @(Get-PackageInventory $extracted)
    if ($manifest.source_commit -ne $head -or $manifest.files.Count -ne $actual.Count) {
        throw 'Extracted package inventory or source identity differs.'
    }
    $listed = @{}
    foreach ($entry in $manifest.files) {
        if ($listed.ContainsKey($entry.path)) { throw 'Duplicate file in package inventory.' }
        $listed.Add($entry.path, $entry)
    }
    foreach ($entry in $actual) {
        $expected = $listed[$entry.path]
        if ($null -eq $expected -or $expected.bytes -ne $entry.bytes -or $expected.sha256 -cne $entry.sha256) {
            throw "Extracted package file differs: $($entry.path)"
        }
    }
    & (Join-Path $extracted 'FAULTMINE-foundry.exe') --out (Join-Path $extracted 'review') --count 48 --frames 16 --verify
    if ($LASTEXITCODE -ne 0) { throw 'Fresh CPU replay from the extracted review ZIP failed.' }
    Invoke-Research (Join-Path $extracted 'FAULTMINE-explore.exe') @('verify','--out',(Join-Path $extracted 'extended/campaign'))
    foreach ($kind in @('excavation','morph')) {
        Invoke-Research (Join-Path $extracted 'FAULTMINE-score.exe') @('render','--score',(Join-Path $extracted "extended/$kind/piece.fmscore"),'--out',(Join-Path $extracted "extended/$kind"),'--verify')
    }
    Write-Output 'Extracted Renaissance review package inventory and all canonical replay gates passed.'
}
finally {
    Remove-Item $check -Recurse -Force -ErrorAction SilentlyContinue
}
Get-FileHash $archive -Algorithm SHA256 | Format-List
Write-Output $archive
