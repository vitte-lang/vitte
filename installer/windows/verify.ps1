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
        Write-VitteLog -Level WARN -Message ("no Vitte manifest found at {0}" -f (Join-Path $prefixPath 'share\vitte\install-manifest.json'))
        exit 3
    }
    Test-VitteOwnedFiles -Prefix $prefixPath -Manifest $manifest | Out-Null
    Write-VitteLog -Message ("manifest and SHA-256 checks passed for Vitte {0} at {1}" -f $manifest.version, $prefixPath)
    if ($ManifestOnly) { exit 0 }

    $compilerPath = Join-Path $prefixPath 'bin\vittec.exe'
    if (-not (Test-Path -LiteralPath $compilerPath -PathType Leaf)) {
        Write-VitteLog -Level WARN -Message 'The manifest contains no native Windows vittec.exe; full compiler verification cannot run.'
        exit 3
    }
    $pe = Get-VittePEInfo -Path $compilerPath
    Write-VitteLog -Message ("vittec.exe is a PE executable for {0}" -f $pe.Architecture)
    if ($pe.Architecture -ne 'x86_64') {
        Write-VitteLog -Level WARN -Message 'Only QBE amd64_win code generation is present; ARM64 and x86 native compiler targets are not implemented.'
        exit 3
    }
    $hostArchitecture = if ($env:PROCESSOR_ARCHITEW6432) { $env:PROCESSOR_ARCHITEW6432 } else { $env:PROCESSOR_ARCHITECTURE }
    if ($hostArchitecture -notin @('AMD64', 'x64')) {
        Write-VitteLog -Level WARN -Message "The installed x64 package is not validated on host architecture $hostArchitecture."
        exit 3
    }
    $validationPath = Join-Path $prefixPath 'share\vitte\windows-validation.json'
    if (-not (Test-Path -LiteralPath $validationPath -PathType Leaf)) {
        Write-VitteLog -Level WARN -Message 'No native Windows validation report is installed.'
        exit 3
    }
    $validation = Get-Content -LiteralPath $validationPath -Raw | ConvertFrom-Json
    if ($validation.product -ne 'Vitte' -or $validation.version -ne $manifest.version -or $validation.architecture -ne 'x86_64' -or $validation.native_windows -ne $true -or $validation.qbe_target -ne 'amd64_win') {
        Write-VitteLog -Level WARN -Message 'The native validation report does not match this x64 Windows installation.'
        exit 3
    }
    foreach ($check in @('compiler_starts', 'qbe_emits_amd64_win_assembly', 'assembler_generates_pe_coff_objects', 'linker_generates_pe', 'generated_executable_runs', 'module_imports', 'memory_runtime', 'external_calls')) {
        $property = $validation.checks.PSObject.Properties[$check]
        if (-not $property -or $property.Value -ne $true) {
            Write-VitteLog -Level WARN -Message "The native Windows validation report is incomplete at checks.$check."
            exit 3
        }
    }
    $missingDependencies = @(Get-VitteMissingNativeBuildDependencies)
    if ($missingDependencies.Count -gt 0) {
        Write-VitteLog -Level WARN -Message ('Required native build dependencies are missing: ' + ($missingDependencies -join ', '))
        exit 3
    }
    if (-not $DryRun) {
        $compilerOutput = (& $compilerPath '-v' 2>&1 | Out-String).Trim()
        if ($LASTEXITCODE -ne 0 -or $compilerOutput -notmatch [regex]::Escape([string]$manifest.version)) {
            Write-VitteLog -Level WARN -Message "vittec.exe did not report package version $($manifest.version)."
            exit 3
        }
        $qbePath = Join-Path $prefixPath 'bin\qbe.exe'
        $qbeProbe = Get-VitteQbeProbe -QbePath $qbePath -Architecture 'x86_64'
        if (-not $qbeProbe.EmitsAssembly) {
            Write-VitteLog -Level WARN -Message ('QBE amd64_win probe failed: ' + $qbeProbe.Message)
            exit 3
        }
    }
    $moduleRoot = Join-Path $prefixPath 'lib\vitte\package'
    $moduleFiles = @(Get-ChildItem -LiteralPath $moduleRoot -Filter '*.vitl' -File -Recurse)
    if ($moduleFiles.Count -eq 0) { throw 'No installed .vitl modules were found.' }
    Write-VitteLog -Message ("Native x64 manifest, compiler and QBE probes passed for Vitte {0}; {1} .vitl modules found. End-to-end behavior is covered by the packaged validation report." -f $manifest.version, $moduleFiles.Count)
    exit 0
} catch {
    Write-VitteLog -Level ERROR -Message $_.Exception.Message
    exit 1
}
