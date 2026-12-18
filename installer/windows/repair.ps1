[CmdletBinding()]
param(
    [switch]$Help, [switch]$Version, [string]$Prefix,
    [switch]$User, [switch]$System, [switch]$Yes, [switch]$Silent,
    [switch]$DryRun, [switch]$Offline, [string]$LogPath
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'common.ps1')
if ($Help) { Write-Output 'Usage: repair.ps1 [-User|-System] [-Prefix DIR] [-Yes] [-Silent] [-DryRun] [-Offline] [-LogPath FILE]'; exit 0 }
if ($Version) { Write-Output ('vitte-installer ' + (Get-VitteVersion)); exit 0 }
if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) { [Console]::Error.WriteLine('The Vitte Windows repair helper must run on Windows.'); exit 2 }
try {
    if ($User -and $System) { throw 'Choose only one of -User or -System.' }
    $effectiveUser = $User -or (-not $System -and -not $Prefix)
    $prefixPath = Get-VitteDefaultPrefix -User:$effectiveUser -System:$System -Prefix $Prefix
    $log = Start-VitteLog -Path $LogPath -DryRun:$DryRun
    if ($log) { Write-VitteLog -Message ("log file: {0}" -f $log) }
    $hostInfo = Get-VitteHostInfo -SkipQbeProbe:$DryRun
    Write-VitteHostReport -HostInfo $hostInfo
    Write-VitteLog -Message ("requested repair; prefix={0}; offline={1}" -f $prefixPath, [bool]$Offline)
    Write-VitteLog -Level WARN -Message 'Repair is unavailable because no native Windows Vitte installation is supported; no files or settings were changed.'
    Write-VitteWsl2Alternative
    exit 3
} catch { Write-VitteLog -Level ERROR -Message $_.Exception.Message; exit 1 }
