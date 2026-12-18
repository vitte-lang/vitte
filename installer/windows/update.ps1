[CmdletBinding()]
param(
    [switch]$Help, [switch]$Version, [string]$Prefix, [string]$Payload,
    [switch]$User, [switch]$System, [switch]$Yes, [switch]$Silent,
    [switch]$DryRun, [switch]$Offline, [switch]$Force, [string]$LogPath
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'common.ps1')
if ($Help) { Write-Output 'Usage: update.ps1 -Payload DIR [-User|-System] [-Prefix DIR] [-Yes] [-Silent] [-DryRun] [-Offline] [-Force] [-LogPath FILE]'; exit 0 }
if ($Version) { Write-Output ('vitte-installer ' + (Get-VitteVersion)); exit 0 }
if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) { [Console]::Error.WriteLine('The Vitte Windows updater must run on Windows.'); exit 2 }
try {
    if ($User -and $System) { throw 'Choose only one of -User or -System.' }
    $effectiveUser = $User -or (-not $System -and -not $Prefix)
    $prefixPath = Get-VitteDefaultPrefix -User:$effectiveUser -System:$System -Prefix $Prefix
    if ($Payload) {
        if ($Silent -and -not $Yes -and -not $DryRun) { throw 'Silent update requires -Yes.' }
        if ($System -and -not (Test-VitteAdministrator) -and -not $DryRun) { throw 'System-scope update requires an elevated PowerShell process.' }
        $helper = Join-Path $PSScriptRoot 'packaging\install-payload.ps1'
        if (-not (Test-Path -LiteralPath $helper -PathType Leaf)) { $helper = Join-Path $PSScriptRoot 'install-payload.ps1' }
        if (-not (Test-Path -LiteralPath $helper -PathType Leaf)) { throw 'The payload update helper is missing beside update.ps1.' }
        & $helper -Payload $Payload -Prefix $prefixPath -Scope $(if ($System) { 'Machine' } else { 'User' }) -Update -DryRun:$DryRun -Silent:$Silent -Yes:$Yes -PowerShellUninstaller -LogPath $LogPath
        exit 0
    }
    $log = Start-VitteLog -Path $LogPath -DryRun:$DryRun
    if ($log) { Write-VitteLog -Message ("log file: {0}" -f $log) }
    $hostInfo = Get-VitteHostInfo -SkipQbeProbe:$DryRun
    Write-VitteHostReport -HostInfo $hostInfo
    Write-VitteLog -Message ("requested update; prefix={0}; offline={1}; force={2}" -f $prefixPath, [bool]$Offline, [bool]$Force)
    Write-VitteLog -Level WARN -Message 'Update is unavailable because no native Windows Vitte installation is supported; no files or settings were changed.'
    Write-VitteWsl2Alternative
    exit 3
} catch { Write-VitteLog -Level ERROR -Message $_.Exception.Message; exit 1 }
