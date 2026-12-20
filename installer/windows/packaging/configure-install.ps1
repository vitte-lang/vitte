[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Prefix,
    [Parameter(Mandatory = $true)][ValidateSet('User', 'Machine')][string]$Scope,
    [Parameter(Mandatory = $true)][string]$Version,
    [switch]$PowerShellUninstaller
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2.0
. (Join-Path $PSScriptRoot 'common.ps1')

try {
    $root = [IO.Path]::GetFullPath($Prefix).TrimEnd('\')
    $null = Assert-VitteNoReparsePath -Path $root
    if (-not (Test-Path -LiteralPath (Join-Path $root 'bin\vittec.exe') -PathType Leaf)) { throw 'vittec.exe is missing from the selected install directory.' }
    if ($Scope -eq 'Machine' -and -not (Test-VitteAdministrator)) { throw 'Machine-scope installation requires an elevated PowerShell process.' }
    $manifestPath = Join-Path $root 'share\vitte\install-manifest.json'
    $originalManifest = [IO.File]::ReadAllBytes($manifestPath)
    $manifest = Get-Content -LiteralPath $manifestPath -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($manifest.product -ne 'Vitte' -or [int]$manifest.schema_version -ne 1) { throw 'The packaged file manifest is invalid.' }
    $oldScopeProperty = $manifest.PSObject.Properties['scope']
    if ($oldScopeProperty -and $manifest.scope -in @('user', 'system')) {
        $requestedScope = if ($Scope -eq 'Machine') { 'system' } else { 'user' }
        if ($manifest.scope -ne $requestedScope) { throw 'Changing an existing installation between user and machine scope requires uninstalling it first.' }
    }
    $target = if ($Scope -eq 'Machine') { [EnvironmentVariableTarget]::Machine } else { [EnvironmentVariableTarget]::User }
    $oldPath = [Environment]::GetEnvironmentVariable('Path', $target)
    $providerRoot = if ($Scope -eq 'Machine') { 'HKLM:' } else { 'HKCU:' }
    $key = Join-Path $providerRoot 'Software\Microsoft\Windows\CurrentVersion\Uninstall\Vitte'
    $keyExisted = Test-Path -LiteralPath $key
    $oldRegistryValues = @{}
    $oldRegistryKinds = @{}
    if ($keyExisted) {
        $existing = Get-ItemProperty -LiteralPath $key
        $locationProperty = $existing.PSObject.Properties['InstallLocation']
        $nameProperty = $existing.PSObject.Properties['DisplayName']
        $samePrefix = $false
        if ($locationProperty -and $nameProperty -and $existing.DisplayName -like 'Vitte*') {
            try { $samePrefix = [string]::Equals([IO.Path]::GetFullPath([string]$existing.InstallLocation).TrimEnd('\'), $root, [StringComparison]::OrdinalIgnoreCase) } catch { }
        }
        if (-not $samePrefix) { throw 'A Vitte uninstall registry key already points to another installation; refusing to replace it.' }
        $registryHive = if ($Scope -eq 'Machine') { [Microsoft.Win32.Registry]::LocalMachine } else { [Microsoft.Win32.Registry]::CurrentUser }
        $registryKey = $registryHive.OpenSubKey('Software\Microsoft\Windows\CurrentVersion\Uninstall\Vitte', $false)
        try {
            if ($registryKey.GetSubKeyNames().Count -gt 0) { throw 'The existing uninstall registry key has subkeys and cannot be safely replaced.' }
            foreach ($valueName in $registryKey.GetValueNames()) {
                $oldRegistryValues[$valueName] = $registryKey.GetValue($valueName)
                $oldRegistryKinds[$valueName] = $registryKey.GetValueKind($valueName).ToString()
            }
        } finally { $registryKey.Close() }
    }
    try {
    $verifiedEntries = New-Object 'System.Collections.Generic.List[object]'
    foreach ($entry in @($manifest.files)) {
        $relative = [string]$entry.path
        $file = Resolve-VitteManifestFile -Prefix $root -RelativePath $relative
        if (-not (Test-Path -LiteralPath $file -PathType Leaf)) {
            if ($relative.StartsWith('share/docs/', [StringComparison]::OrdinalIgnoreCase) -or $relative.StartsWith('share/examples/', [StringComparison]::OrdinalIgnoreCase)) { continue }
            throw "A required installed file is missing: $relative"
        }
        $actualHash = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($actualHash -ne ([string]$entry.sha256).ToLowerInvariant()) { throw "Installed file does not match the package manifest: $relative" }
        $verifiedEntries.Add($entry)
    }
    $manifest.files = @($verifiedEntries.ToArray())
    $manifest | Add-Member -NotePropertyName scope -NotePropertyValue $(if ($Scope -eq 'Machine') { 'system' } else { 'user' }) -Force
    $manifest | Add-Member -NotePropertyName environment -NotePropertyValue ([pscustomobject]@{
        modified = $true
        path_scope = $Scope
        path_entry = (Join-Path $root 'bin')
    }) -Force
    [IO.File]::WriteAllText($manifestPath, (($manifest | ConvertTo-Json -Depth 8) + [Environment]::NewLine), [Text.UTF8Encoding]::new($false))

    $pathEntry = [IO.Path]::GetFullPath((Join-Path $root 'bin')).TrimEnd('\')
    $currentPath = [Environment]::GetEnvironmentVariable('Path', $target)
    $segments = @($currentPath -split ';' | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
    $present = $false
    foreach ($segment in $segments) {
        try { if ([string]::Equals([IO.Path]::GetFullPath($segment.Trim('"')).TrimEnd('\'), $pathEntry, [StringComparison]::OrdinalIgnoreCase)) { $present = $true } } catch { }
    }
    if (-not $present) { $segments += $pathEntry }
    [Environment]::SetEnvironmentVariable('Path', ($segments -join ';'), $target)

    $null = New-Item -Path $key -Force
    $uninstaller = Join-Path $root 'uninstall.exe'
    if ($PowerShellUninstaller) {
        $powerShellDirectory = if ($env:PROCESSOR_ARCHITEW6432) { Join-Path $env:WINDIR 'Sysnative\WindowsPowerShell\v1.0' } else { Join-Path $env:WINDIR 'System32\WindowsPowerShell\v1.0' }
        $powerShell = Join-Path $powerShellDirectory 'powershell.exe'
        $scriptPath = Join-Path $root 'share\vitte\installer\uninstall.ps1'
        if (-not (Test-Path -LiteralPath $powerShell -PathType Leaf) -or -not (Test-Path -LiteralPath $scriptPath -PathType Leaf)) { throw 'The PowerShell uninstall command could not be configured.' }
        $uninstaller = ('"{0}" -NoLogo -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "{1}" -Prefix "{2}" -Yes' -f $powerShell, $scriptPath, $root)
    }
    $values = [ordered]@{
        DisplayName = 'Vitte'
        DisplayVersion = $Version
        Publisher = 'VitteFoundation'
        InstallLocation = $root
        UninstallString = if ($PowerShellUninstaller) { $uninstaller } else { ('"' + $uninstaller + '" /SCOPE=' + $Scope) }
        QuietUninstallString = if ($PowerShellUninstaller) { $uninstaller + ' -Silent' } else { ('"' + $uninstaller + '" /S /SCOPE=' + $Scope) }
        NoModify = 1
        NoRepair = 1
    }
    foreach ($name in $values.Keys) {
        $kind = if ($name -in @('NoModify', 'NoRepair')) { 'DWord' } else { 'String' }
        New-ItemProperty -LiteralPath $key -Name $name -Value $values[$name] -PropertyType $kind -Force | Out-Null
    }
    Test-VitteOwnedFiles -Prefix $root -Manifest $manifest | Out-Null
    try {
        $nativeType = @'
using System;
using System.Runtime.InteropServices;
namespace VitteInstaller {
    public static class NativeMethods {
        [DllImport("user32.dll", CharSet = CharSet.Auto, SetLastError = true)]
        public static extern IntPtr SendMessageTimeout(IntPtr hWnd, int msg, IntPtr wParam, string lParam, int flags, int timeout, out IntPtr result);
    }
}
'@
        Add-Type -TypeDefinition $nativeType -ErrorAction SilentlyContinue
        $messageResult = [IntPtr]::Zero
        [void][VitteInstaller.NativeMethods]::SendMessageTimeout([IntPtr]::Zero, 0x1A, [IntPtr]::Zero, 'Environment', 2, 5000, [ref]$messageResult)
    } catch { }
    } catch {
        [IO.File]::WriteAllBytes($manifestPath, $originalManifest)
        [Environment]::SetEnvironmentVariable('Path', $oldPath, $target)
        if ($keyExisted) {
            Remove-Item -LiteralPath $key -Recurse -Force -ErrorAction SilentlyContinue
            $null = New-Item -LiteralPath $key -Force
            foreach ($valueName in $oldRegistryValues.Keys) {
                New-ItemProperty -LiteralPath $key -Name $valueName -Value $oldRegistryValues[$valueName] -PropertyType $oldRegistryKinds[$valueName] -Force -ErrorAction SilentlyContinue | Out-Null
            }
        } else {
            Remove-Item -LiteralPath $key -Recurse -Force -ErrorAction SilentlyContinue
        }
        throw
    }
    Write-Output "Registered Vitte $Version ($Scope) at $root."
    exit 0
} catch {
    [Console]::Error.WriteLine(('Vitte install configuration failed: ' + $_.Exception.Message))
    exit 1
}
