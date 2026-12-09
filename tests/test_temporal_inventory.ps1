param(
    [string]$VerifierPath = (Join-Path (Split-Path -Parent $PSScriptRoot) 'scripts/verify-temporal-inventory.ps1'),
    [Parameter(Mandatory = $true)][string]$ReportPath
)
$ErrorActionPreference = 'Stop'
$VerifierPath = (Get-Item -LiteralPath $VerifierPath).FullName
$checks = New-Object 'System.Collections.Generic.List[object]'
$owned = Join-Path ([IO.Path]::GetTempPath()) ('FAULTMINE-inventory-test-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $owned | Out-Null
function Write-Manifest([string]$Root, [object[]]$Entries) {
    [ordered]@{ manifest_version = 1; source_commit = ('0' * 40); files = @($Entries) } |
        ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $Root 'PACKAGE-FILES.json') -Encoding utf8
}
function Get-Entries([string]$Root) {
    @(Get-ChildItem -LiteralPath $Root -Recurse -Force -File |
        Where-Object { $_.Name -cne 'PACKAGE-FILES.json' } |
        Sort-Object FullName | ForEach-Object {
            [ordered]@{
                path = $_.FullName.Substring($Root.Length + 1).Replace('\', '/')
                bytes = $_.Length
                sha256 = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
            }
        })
}
function New-Fixture([string]$Name) {
    $root = Join-Path $owned $Name
    New-Item -ItemType Directory -Path (Join-Path $root 'nested') | Out-Null
    Copy-Item -LiteralPath $VerifierPath -Destination (Join-Path $root 'VERIFY-INVENTORY.ps1')
    [IO.File]::WriteAllText((Join-Path $root 'alpha.txt'), 'alpha payload')
    [IO.File]::WriteAllText((Join-Path $root 'beta.txt'), 'beta payload')
    [IO.File]::WriteAllText((Join-Path $root 'nested/gamma.txt'), 'gamma payload')
    Write-Manifest $root (Get-Entries $root)
    return $root
}
function Get-Snapshot([string]$Root) {
    $records = New-Object 'System.Collections.Generic.List[object]'
    $pending = New-Object 'System.Collections.Generic.Stack[string]'
    $pending.Push($Root)
    while ($pending.Count -gt 0) {
        foreach ($item in @(Get-ChildItem -LiteralPath ($pending.Pop()) -Force)) {
            $linked = [bool]($item.Attributes -band [IO.FileAttributes]::ReparsePoint)
            $hash = if (-not $item.PSIsContainer -and -not $linked) { (Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256).Hash } else { '' }
            $records.Add([ordered]@{
                path = $item.FullName.Substring($Root.Length + 1)
                modified = $item.LastWriteTimeUtc.Ticks
                attributes = [long]$item.Attributes
                hash = $hash
            })
            if ($item.PSIsContainer -and -not $linked) { $pending.Push($item.FullName) }
        }
    }
    return (@($records | Sort-Object path) | ConvertTo-Json -Depth 4 -Compress)
}
function Check-Fixture([string]$Name, [string]$Root, [bool]$Accept) {
    $before = Get-Snapshot $Root
    $accepted = $true; $reason = ''
    try { & (Join-Path $Root 'VERIFY-INVENTORY.ps1') | Out-Null }
    catch { $accepted = $false; $reason = $_.Exception.Message }
    $unchanged = (Get-Snapshot $Root) -ceq $before
    $passed = ($accepted -eq $Accept) -and $unchanged
    $checks.Add([ordered]@{ name = $Name; passed = $passed; accepted = $accepted; unchanged = $unchanged; reason = $reason })
    if (-not $passed) { throw "Inventory fixture failed: $Name; $reason" }
}
$status = 'passed'
try {
    Check-Fixture 'canonical inventory succeeds read-only' (New-Fixture 'canonical') $true
    foreach ($alias in @('./alpha.txt', 'nested//gamma.txt', 'nested/./gamma.txt', 'alpha.txt.', 'alpha.txt ')) {
        $root = New-Fixture ('alias-' + $checks.Count)
        $entries = @(Get-Entries $root)
        $donorPath = if ($alias.StartsWith('nested')) { 'nested/gamma.txt' } else { 'alpha.txt' }
        $donor = @($entries | Where-Object { $_.path -eq $donorPath })[0]
        foreach ($entry in $entries) {
            if ($entry.path -eq 'beta.txt') { $entry.path = $alias; $entry.bytes = $donor.bytes; $entry.sha256 = $donor.sha256 }
        }
        Write-Manifest $root $entries
        Check-Fixture ("path alias rejected: " + $alias) $root $false
    }
    $root = New-Fixture 'duplicate'
    $entries = @(Get-Entries $root); $donor = @($entries | Where-Object { $_.path -eq 'alpha.txt' })[0]
    foreach ($entry in $entries) {
        if ($entry.path -eq 'beta.txt') { $entry.path = 'alpha.txt'; $entry.bytes = $donor.bytes; $entry.sha256 = $donor.sha256 }
    }
    Write-Manifest $root $entries
    Check-Fixture 'duplicate entry rejected read-only' $root $false

    $root = New-Fixture 'missing'
    Remove-Item -LiteralPath (Join-Path $root 'beta.txt')
    Check-Fixture 'missing file rejected read-only' $root $false
    $root = New-Fixture 'extra'
    [IO.File]::WriteAllText((Join-Path $root 'extra.txt'), 'unlisted payload')
    Check-Fixture 'additional file rejected read-only' $root $false
    $root = New-Fixture 'same-count'
    Remove-Item -LiteralPath (Join-Path $root 'beta.txt')
    [IO.File]::WriteAllText((Join-Path $root 'replacement.txt'), 'beta payload')
    Check-Fixture 'same-count replacement rejected read-only' $root $false

    $root = New-Fixture 'directory-link'
    $target = Join-Path $owned 'link-target'
    New-Item -ItemType Directory -Path $target | Out-Null
    [IO.File]::WriteAllText((Join-Path $target 'gamma.txt'), 'gamma payload')
    Remove-Item -LiteralPath (Join-Path $root 'nested') -Recurse
    $linkType = if ([Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT) { 'Junction' } else { 'SymbolicLink' }
    New-Item -ItemType $linkType -Path (Join-Path $root 'nested') -Target $target | Out-Null
    Check-Fixture 'linked directory with matching payload rejected read-only' $root $false
    if ([IO.File]::ReadAllText((Join-Path $target 'gamma.txt')) -cne 'gamma payload') { throw 'Verifier changed the linked target.' }
} catch {
    $status = 'failed'
    $checks.Add([ordered]@{ name = 'execution'; passed = $false; error = $_.Exception.Message })
} finally {
    # Every fixture and the junction target belongs to this one GUID directory.
    Remove-Item -LiteralPath $owned -Recurse -Force -ErrorAction SilentlyContinue
}
$reportParent = Split-Path -Parent $ReportPath
if ($reportParent) { New-Item -ItemType Directory -Path $reportParent -Force | Out-Null }
[ordered]@{
    format = 'faultmine-temporal-inventory-qualification'; version = 1; status = $status
    verifier_sha256 = (Get-FileHash -LiteralPath $VerifierPath -Algorithm SHA256).Hash.ToLowerInvariant()
    checks = $checks.ToArray()
} | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $ReportPath -Encoding utf8
Write-Output "Temporal inventory fixtures: $status / $($checks.Count) checks / $ReportPath"
if ($status -ne 'passed') { throw 'Temporal inventory qualification failed.' }
