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
function Invoke-LegacyPowerShell([string]$Arguments) {
    $start = New-Object System.Diagnostics.ProcessStartInfo
    $start.FileName = $legacyPowerShell
    $start.Arguments = $Arguments
    $start.WorkingDirectory = $owned
    $start.UseShellExecute = $false
    $start.CreateNoWindow = $true
    $start.RedirectStandardOutput = $true
    $start.RedirectStandardError = $true
    $process = New-Object System.Diagnostics.Process
    $process.StartInfo = $start
    try {
        if (-not $process.Start()) { throw 'Could not start Windows PowerShell 5.1.' }
        # Drain both pipes while waiting; only our bounded four-file fixture runs.
        $stdout = $process.StandardOutput.ReadToEndAsync()
        $stderr = $process.StandardError.ReadToEndAsync()
        if (-not $process.WaitForExit(30000)) {
            $process.Kill()
            $process.WaitForExit()
            throw 'Windows PowerShell inventory fixture exceeded 30 seconds.'
        }
        $output = $stdout.GetAwaiter().GetResult()
        $errorOutput = $stderr.GetAwaiter().GetResult()
        if ($output.Length -gt 65536 -or $errorOutput.Length -gt 65536) {
            throw 'Windows PowerShell inventory fixture exceeded its output bound.'
        }
        return [ordered]@{ exit_code = $process.ExitCode; stdout = $output.Trim(); stderr = $errorOutput.Trim() }
    } finally { $process.Dispose() }
}
function Check-LegacyFixture([string]$Name, [string]$Root) {
    $script = Join-Path $Root 'VERIFY-INVENTORY.ps1'
    if ($script.Contains('"') -or $script.StartsWith('\\?\')) { throw 'Legacy host fixture must use an ordinary logical path.' }
    $before = Get-Snapshot $Root
    # Match VERIFY-TEMPORAL.cmd: this is the system powershell.exe, not pwsh,
    # and the copied shipped script receives its raw, unprefixed long filename.
    $result = Invoke-LegacyPowerShell ('-NoProfile -ExecutionPolicy Bypass -File "' + $script + '"')
    $unchanged = (Get-Snapshot $Root) -ceq $before
    $passed = ($result.exit_code -eq 0) -and $unchanged -and
        ($result.stdout -match 'Read-only inventory verified: 4 files\.')
    $checks.Add([ordered]@{
        name = $Name; passed = $passed; accepted = ($result.exit_code -eq 0); unchanged = $unchanged
        host = $legacyPowerShell; host_version = $legacyHostVersion
        logical_root = $Root; logical_root_characters = $Root.Length
        logical_script_characters = $script.Length; extended_prefix_supplied = $false
        exit_code = $result.exit_code; stdout = $result.stdout; stderr = $result.stderr
    })
    if (-not $passed) { throw "Windows PowerShell inventory fixture failed: $Name; $($result.stderr)" }
}
$status = 'passed'
try {
    if ([Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT) {
        $legacyPowerShell = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
        if (-not (Test-Path -LiteralPath $legacyPowerShell -PathType Leaf)) { throw 'The shipped Windows PowerShell host is unavailable.' }
        $version = Invoke-LegacyPowerShell '-NoProfile -Command "$PSVersionTable.PSVersion.ToString()"'
        $legacyHostVersion = $version.stdout
        $versionPassed = ($version.exit_code -eq 0) -and ($legacyHostVersion -match '^5\.1\.\d+\.\d+$')
        $checks.Add([ordered]@{
            name = 'exact shipped Windows PowerShell 5.1 host'; passed = $versionPassed
            host = $legacyPowerShell; host_version = $legacyHostVersion; exit_code = $version.exit_code
        })
        if (-not $versionPassed) { throw "The shipped verification host was not Windows PowerShell 5.1: $legacyHostVersion" }
        Check-LegacyFixture 'Windows PowerShell 5.1 short-root inventory succeeds read-only' (New-Fixture 'legacy-short')
        $longName = 'legacy-owner-' + [char]0x03bb + '-' + [char]0x96ea
        while ((Join-Path $owned $longName).Length -lt 360) {
            $longName = Join-Path $longName ('segment-' + ('p' * 64))
        }
        $longRoot = New-Fixture $longName
        if ($longRoot.Length -le 350 -or $longRoot.Length -gt 768) { throw 'Legacy host long-root fixture is outside its 351..768 character bound.' }
        Check-LegacyFixture 'Windows PowerShell 5.1 >350-character Unicode root inventory succeeds read-only' $longRoot
    }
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
