[CmdletBinding()]
param(
    [switch]$Help, [switch]$Version, [string]$Prefix,
    [switch]$User, [switch]$System, [switch]$ManifestOnly,
    [switch]$DryRun, [string]$LogPath
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'common.ps1')
if ($Help) { Write-Output 'Usage: verify.ps1 [-User|-System] [-Prefix DIR] [-ManifestOnly] [-DryRun] [-LogPath FILE]'; exit 0 }
if ($Version) { Write-Output ('vitte-installer ' + (Get-VitteVersion)); exit 0 }
if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) { [Console]::Error.WriteLine('The Vitte Windows verifier must run on Windows.'); exit 2 }

try {
    if ($User -and $System) { throw 'Choose only one of -User or -System.' }
    $effectiveUser = $User -or (-not $System -and -not $Prefix)
    $prefixPath = Get-VitteDefaultPrefix -User:$effectiveUser -System:$System -Prefix $Prefix
    $log = Start-VitteLog -Path $LogPath -DryRun:$DryRun
    if ($log) { Write-VitteLog -Message ("log file: {0}" -f $log) }
    $manifest = Get-VitteManifest -Prefix $prefixPath
    if (-not $manifest) {
        Write-VitteLog -Level WARN -Message ("no Vitte manifest found at {0}" -f (Join-Path $prefixPath 'share\\vitte\\install-manifest.json'))
        exit 3
    }
    Test-VitteOwnedFiles -Prefix $prefixPath -Manifest $manifest | Out-Null
    Write-VitteLog -Message ("manifest and SHA-256 checks passed for Vitte {0} at {1}" -f $manifest.version, $prefixPath)
    if ($ManifestOnly) { exit 0 }
    Write-VitteLog -Level WARN -Message 'Native Windows compiler verification is unavailable: the LLVM Windows build, runtime, PE/COFF link path and execution suite have not been validated.'
    exit 3
} catch {
    Write-VitteLog -Level ERROR -Message $_.Exception.Message
    exit 1
}
