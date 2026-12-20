[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Prefix,
    [Parameter(Mandatory = $true)][ValidateSet('User', 'Machine')][string]$Scope,
    [Parameter(Mandatory = $true)][string]$StageManifest
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2.0
. (Join-Path $PSScriptRoot 'common.ps1')
try {
    $root = [IO.Path]::GetFullPath($Prefix).TrimEnd('\')
    if (-not $root -or $root -eq [IO.Path]::GetPathRoot($root).TrimEnd('\')) { throw 'Refusing to install into a drive root.' }
    $null = Assert-VitteNoReparsePath -Path $root
    $staged = Get-Content -LiteralPath $StageManifest -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($staged.product -ne 'Vitte' -or [int]$staged.schema_version -ne 1 -or -not $staged.files) { throw 'The packaged file manifest is invalid.' }
    $old = Get-VitteManifest -Prefix $root
    if ($old) {
        Test-VitteOwnedFiles -Prefix $root -Manifest $old | Out-Null
        $oldScope = [string]$old.scope
        $requestedScope = if ($Scope -eq 'Machine') { 'system' } else { 'user' }
        if ($oldScope -in @('user', 'system') -and $oldScope -ne $requestedScope) {
            throw 'Changing an existing installation between user and machine scope requires uninstalling it first.'
        }
        $owned = @{}
        foreach ($entry in @($old.files)) { $owned[[string]$entry.path] = ([string]$entry.sha256).ToLowerInvariant() }
        foreach ($entry in @($staged.files)) {
            $relative = [string]$entry.path
            $target = Resolve-VitteManifestFile -Prefix $root -RelativePath $relative
            if (-not (Test-Path -LiteralPath $target -PathType Leaf)) { continue }
            if (-not $owned.ContainsKey($relative)) { throw "Refusing to overwrite an unowned file: $relative" }
            $actual = (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash.ToLowerInvariant()
            if ($actual -ne $owned[$relative]) { throw "Refusing to overwrite a modified user file: $relative" }
        }
        $existingUninstaller = Join-Path $root 'uninstall.exe'
        if ((Test-Path -LiteralPath $existingUninstaller -PathType Leaf) -and -not $old) { throw 'Refusing to replace an unowned uninstall.exe.' }
    } elseif (Test-Path -LiteralPath $root -PathType Container) {
        $contents = @(Get-ChildItem -LiteralPath $root -Force -Recurse)
        if ($contents | Where-Object { -not $_.PSIsContainer } | Select-Object -First 1) {
            throw 'The selected directory contains files but has no Vitte manifest; choose an empty directory.'
        }
    }
    Write-Output "Installation target is safe: $root ($Scope)."
    exit 0
} catch {
    [Console]::Error.WriteLine(('Vitte installation preflight failed: ' + $_.Exception.Message))
    exit 1
}
