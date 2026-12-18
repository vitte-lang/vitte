[CmdletBinding()]
param(
    [switch]$Help,
    [switch]$Version,
    [string]$Prefix,
    [string]$Payload,
    [switch]$User,
    [switch]$System,
    [switch]$Yes,
    [switch]$Silent,
    [switch]$DryRun,
    [switch]$Offline,
    [switch]$NoDependencies,
    [switch]$Force,
    [switch]$Update,
    [switch]$Repair,
    [string]$LogPath
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'common.ps1')

if ($Help) {
    @'
Vitte Windows installer

Usage: install.ps1 [-User|-System] [-Prefix DIR] [-Payload DIR] [-Yes] [-Silent] [-DryRun] [-Offline] [-NoDependencies] [-Update] [-Repair] [-Force] [-LogPath FILE]

Provide -Payload with a validated native Windows payload directory to install
it. Without a validated payload, this release only diagnoses the host and
exits with code 3 without installing software or changing PATH or the registry.
The current compiler sources and Bash driver have no validated native Windows
build. WSL2 runs Linux ELF programs; it does not produce Windows EXEs.
'@ | Write-Output
    exit 0
}
if ($Version) { Write-Output ('vitte-installer ' + (Get-VitteVersion)); exit 0 }
if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) {
    [Console]::Error.WriteLine('The Vitte Windows installer must run on Windows.')
    exit 2
}

try {
    if ($User -and $System) { throw 'Choose only one of -User or -System.' }
    $effectiveUser = $User -or (-not $System -and -not $Prefix)
    $prefixPath = Get-VitteDefaultPrefix -User:$effectiveUser -System:$System -Prefix $Prefix
    if ($Payload) {
        if ($Repair) { throw 'Repair from an external payload is not supported; use -Payload with -Update after verifying the existing installation.' }
        if (($Update -or $Force) -and -not $Payload) { throw 'Updates require a validated -Payload directory.' }
        if (($Update -or $Repair) -and -not (Test-Path -LiteralPath (Join-Path $prefixPath 'share\vitte\install-manifest.json') -PathType Leaf)) {
            throw 'An update requires an existing Vitte install manifest at the selected prefix.'
        }
        if ($System -and -not (Test-VitteAdministrator)) {
            throw 'System-scope installation requires an elevated PowerShell process. Re-run PowerShell as administrator.'
        }
        $helper = Join-Path $PSScriptRoot 'packaging\install-payload.ps1'
        if (-not (Test-Path -LiteralPath $helper -PathType Leaf)) { $helper = Join-Path $PSScriptRoot 'install-payload.ps1' }
        if (-not (Test-Path -LiteralPath $helper -PathType Leaf)) { throw 'The payload installer helper is missing beside install.ps1.' }
        $scope = if ($System) { 'Machine' } else { 'User' }
        & $helper -Payload $Payload -Prefix $prefixPath -Scope $scope -DryRun:$DryRun -Silent:$Silent -Yes:$Yes -Update:$Update -PowerShellUninstaller -LogPath $LogPath
        exit 0
    }
    if ($Update -or $Repair -or $Force) { throw 'Update, repair, and force require a validated native Windows payload; none is provided by this release.' }
    if ($System -and -not (Test-VitteAdministrator)) {
        Write-Host 'System prefix selected; administrator rights would be required for a native installation.'
    }

    $log = Start-VitteLog -Path $LogPath -DryRun:$DryRun
    if ($log) { Write-VitteLog -Message ("log file: {0}" -f $log) }
    $hostInfo = Get-VitteHostInfo -SkipQbeProbe:$DryRun
    Write-VitteHostReport -HostInfo $hostInfo
    $action = if ($Repair) { 'repair' } elseif ($Update) { 'update' } else { 'install' }
    Write-VitteLog -Message ("requested action={0}; prefix={1}; offline={2}; no-dependencies={3}; force={4}" -f $action, $prefixPath, [bool]$Offline, [bool]$NoDependencies, [bool]$Force)
    Write-VitteLog -Level WARN -Message 'Native installation is unavailable. No dependencies, compiler files, PATH entries or registry values were changed.'
    Write-VitteWsl2Alternative
    exit 3
} catch {
    Write-VitteLog -Level ERROR -Message $_.Exception.Message
    exit 1
}
