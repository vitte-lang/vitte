[CmdletBinding()]
param(
    [switch]$Help,
    [switch]$Version,
    [switch]$Install,
    [switch]$Yes,
    [switch]$Silent,
    [switch]$DryRun,
    [switch]$Offline,
    [switch]$NoDependencies,
    [string]$Prefix,
    [string]$LogPath
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'common.ps1')

if ($Help) {
    @'
Usage: dependencies.ps1 [-Install] [-Yes] [-Silent] [-DryRun] [-Offline] [-Prefix DIR] [-LogPath FILE]

Detects WinGet, Chocolatey, Scoop and MSYS2/Pacman, and reports Git, C compiler,
Make, assembler, linker, C runtime and QBE. It does not install packages while
the native Vitte Windows backend is unsupported.
'@ | Write-Output
    exit 0
}
if ($Version) { Write-Output ('vitte-installer ' + (Get-VitteVersion)); exit 0 }
if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) {
    [Console]::Error.WriteLine('The Vitte Windows dependency helper must run on Windows.')
    exit 2
}

try {
    $log = Start-VitteLog -Path $LogPath -DryRun:$DryRun
    if ($log) { Write-VitteLog -Message ("log file: {0}" -f $log) }
    $hostInfo = Get-VitteHostInfo -SkipQbeProbe:$DryRun
    Write-VitteHostReport -HostInfo $hostInfo
    if ($Install) {
        Write-VitteLog -Level WARN -Message 'No dependency package was installed: tools alone do not port the compiler POSIX APIs or provide a tested native Windows driver and linker path.'
    } elseif ($Offline) {
        Write-VitteLog -Message 'Offline diagnostic complete; no download or package-manager command was run.'
    } elseif ($DryRun) {
        Write-VitteLog -Message 'Dry run complete; no files, packages, PATH entries or registry values were changed.'
    }
    Write-VitteWsl2Alternative
    exit 3
} catch {
    Write-VitteLog -Level ERROR -Message $_.Exception.Message
    exit 1
}
