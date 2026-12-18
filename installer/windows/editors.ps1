[CmdletBinding()]
param(
    [ValidateSet('List', 'Install', 'Uninstall')][string]$Action = 'List',
    [ValidateSet('VSCode', 'VSCodium')][string]$Editor,
    [string]$VsixPath,
    [string]$ExtensionId = 'VitteStudio.vitte-studio',
    [switch]$Yes,
    [switch]$DryRun,
    [string]$LogPath
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'common.ps1')

function Get-VitteEditorInventory {
    $result = New-Object 'System.Collections.Generic.List[object]'
    foreach ($definition in @(
        @{ Name = 'VSCode'; Commands = @('code.cmd', 'code.exe', 'code') },
        @{ Name = 'VSCodium'; Commands = @('codium.cmd', 'codium.exe', 'codium') }
    )) {
        $found = Get-VitteFirstCommand -Names $definition.Commands
        $result.Add([pscustomobject]@{ Name = $definition.Name; Cli = if ($found) { [string]$found.Path } else { $null }; Available = [bool]$found })
    }
    foreach ($definition in @(
        @{ Name = 'Sublime Text'; Path = (Join-Path $env:ProgramFiles 'Sublime Text\sublime_text.exe') },
        @{ Name = 'Notepad++'; Path = (Join-Path $env:ProgramFiles 'Notepad++\notepad++.exe') },
        @{ Name = 'JetBrains Toolbox'; Path = (Join-Path $env:LOCALAPPDATA 'Programs\JetBrains Toolbox\bin\jetbrains-toolbox.exe') }
    )) {
        $present = $definition.Path -and (Test-Path -LiteralPath $definition.Path)
        $result.Add([pscustomobject]@{ Name = $definition.Name; Detected = [bool]$present; Integration = 'No maintained Vitte adapter in this release' })
    }
    return $result.ToArray()
}

function Get-VitteVsixIdentity {
    param([Parameter(Mandatory = $true)][string]$Path)
    $fullPath = [IO.Path]::GetFullPath($Path)
    if (-not (Test-Path -LiteralPath $fullPath -PathType Leaf) -or [IO.Path]::GetExtension($fullPath) -ne '.vsix') {
        throw 'A local .vsix file is required. The installer does not download editor extensions.'
    }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $archive = [IO.Compression.ZipFile]::OpenRead($fullPath)
    try {
        $entry = $archive.GetEntry('extension/package.json')
        if (-not $entry) { throw 'The VSIX archive has no extension/package.json manifest.' }
        $reader = New-Object IO.StreamReader($entry.Open())
        try { $metadata = $reader.ReadToEnd() | ConvertFrom-Json } finally { $reader.Dispose() }
        return [pscustomobject]@{
            Id = ('{0}.{1}' -f [string]$metadata.publisher, [string]$metadata.name)
            Version = [string]$metadata.version
            Path = $fullPath
            Sha256 = (Get-FileHash -LiteralPath $fullPath -Algorithm SHA256).Hash.ToLowerInvariant()
        }
    } finally { $archive.Dispose() }
}

try {
    $log = Start-VitteLog -Path $LogPath -DryRun:$DryRun
    if ($log) { Write-VitteLog -Message ("log file: {0}" -f $log) }
    $inventory = @(Get-VitteEditorInventory)
    if ($Action -eq 'List') {
        foreach ($item in $inventory) {
            if ($item.PSObject.Properties['Available'] -and $item.Available) {
                Write-VitteLog -Message ("{0}: CLI at {1}; local Vitte VSIX integration is available" -f $item.Name, $item.Cli)
            } elseif ($item.PSObject.Properties['Detected'] -and $item.Detected) {
                Write-VitteLog -Message ("{0}: detected; {1}" -f $item.Name, $item.Integration)
            } else { Write-VitteLog -Message ("{0}: not detected" -f $item.Name) }
        }
        exit 0
    }
    if (-not $Editor) { throw '-Editor VSCode or -Editor VSCodium is required.' }
    $selected = $inventory | Where-Object { $_.Name -eq $Editor } | Select-Object -First 1
    if (-not $selected -or -not $selected.Available) { throw "$Editor CLI is unavailable; no editor was changed." }
    if ($Action -eq 'Install') {
        if (-not $VsixPath) { throw '-VsixPath must point to a local Vitte .vsix file.' }
        $vsix = Get-VitteVsixIdentity -Path $VsixPath
        if (-not [string]::Equals($vsix.Id, $ExtensionId, [StringComparison]::OrdinalIgnoreCase)) { throw "Expected VSIX '$ExtensionId', found '$($vsix.Id)'." }
        Write-VitteLog -Message ("local VSIX verified: {0} {1}, SHA-256 {2}" -f $vsix.Id, $vsix.Version, $vsix.Sha256)
        if ($DryRun) { Write-Output ("Would install {0} into {1} via its official CLI." -f $vsix.Id, $Editor); exit 0 }
        if (-not $Yes -and (Read-Host ("Install extension {0} into {1}? [y/N]" -f $vsix.Id, $Editor)) -notmatch '^(?i:y|yes)$') { exit 1 }
        & $selected.Cli '--install-extension' $vsix.Path '--force'
    } else {
        if ($DryRun) { Write-Output ("Would request {0} to uninstall extension {1}." -f $Editor, $ExtensionId); exit 0 }
        if (-not $Yes -and (Read-Host ("Ask {0} to uninstall extension {1}? [y/N]" -f $Editor, $ExtensionId)) -notmatch '^(?i:y|yes)$') { exit 1 }
        & $selected.Cli '--uninstall-extension' $ExtensionId
    }
    if ($LASTEXITCODE -ne 0) { throw "$Editor CLI failed with exit code $LASTEXITCODE." }
    Write-VitteLog -Message ("$Action completed by the $Editor extension manager")
    exit 0
} catch {
    Write-VitteLog -Level ERROR -Message $_.Exception.Message
    exit 1
}
