param()
$ErrorActionPreference = 'Stop'
function Get-InventoryHash([string]$Path) {
    # Windows PowerShell launched from another host can inherit a module path
    # without Get-FileHash. Hash the same bytes through the built-in .NET API.
    $stream = [IO.File]::OpenRead($Path)
    $algorithm = $null
    try {
        $algorithm = [Security.Cryptography.SHA256]::Create()
        return [BitConverter]::ToString($algorithm.ComputeHash($stream)).Replace('-', '').ToLowerInvariant()
    } finally {
        if ($null -ne $algorithm) { $algorithm.Dispose() }
        $stream.Dispose()
    }
}
$rootItem = Get-Item -LiteralPath $PSScriptRoot -Force
if ($rootItem.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Inventory does not admit a linked package root.' }
$root = $rootItem.FullName
$manifest = Get-Content -LiteralPath (Join-Path $root 'PACKAGE-FILES.json') -Raw | ConvertFrom-Json
$listed = @{}
foreach ($entry in $manifest.files) {
    if ($entry.path -isnot [string] -or $entry.path -notmatch '^[A-Za-z0-9_. /-]+$' -or $entry.path.StartsWith('/') -or $listed.ContainsKey($entry.path)) {
        throw 'Invalid or duplicate package inventory path.'
    }
    $parts = $entry.path.Split('/')
    foreach ($part in $parts) {
        if ([string]::IsNullOrEmpty($part) -or $part -eq '.' -or $part -eq '..' -or $part.EndsWith('.') -or $part.EndsWith(' ')) {
            throw 'Inventory paths must use canonical components without aliases.'
        }
    }
    $path = $root
    foreach ($part in $parts) {
        $path = Join-Path $path $part
        $file = Get-Item -LiteralPath $path -Force
        if ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Inventory does not admit linked files or directories.' }
    }
    if ($file.PSIsContainer) { throw 'Inventory entry must name a regular file.' }
    if ($file.Length -ne $entry.bytes -or (Get-InventoryHash $path) -cne $entry.sha256) {
        throw "Package file differs: $($entry.path)"
    }
    $listed.Add($entry.path, $true)
}
# Inspect each directory before descending, including unlisted/hidden entries.
# A count alone cannot prove that every actual file was named in the manifest.
$actual = @{}
$pending = New-Object 'System.Collections.Generic.Stack[string]'
$pending.Push($root)
while ($pending.Count -gt 0) {
    foreach ($file in @(Get-ChildItem -LiteralPath ($pending.Pop()) -Force)) {
        if ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Inventory does not admit linked files or directories.' }
        if ($file.PSIsContainer) { $pending.Push($file.FullName); continue }
        $relative = $file.FullName.Substring($root.Length + 1).Replace('\', '/')
        if ($relative -ceq 'PACKAGE-FILES.json') { continue }
        if (-not $listed.ContainsKey($relative) -or $actual.ContainsKey($relative)) { throw "Package contains an unlisted or aliased file: $relative" }
        $actual.Add($relative, $true)
    }
}
if ($actual.Count -ne $listed.Count) { throw 'Package contains missing or additional files.' }
Write-Output "Read-only inventory verified: $($listed.Count) files."
