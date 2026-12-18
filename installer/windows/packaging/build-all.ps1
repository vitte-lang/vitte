[CmdletBinding(SupportsShouldProcess = $true)]
param(
    [Parameter(Mandatory = $true)][string]$StageRoot,
    [string]$OutputDirectory = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..\dist\windows')),
    [string]$SourceRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..')),
    [ValidateSet('NSIS', 'MSI', 'ZIP')][string[]]$Format = @('NSIS', 'MSI', 'ZIP'),
    [string]$ReleaseBaseUrl,
    [string]$CertificateThumbprint,
    [switch]$Sign,
    [switch]$DryRun
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2.0
. (Join-Path $PSScriptRoot 'common.ps1')
try {
    if ($Sign -and -not $CertificateThumbprint) { throw '-Sign requires an installed certificate thumbprint with a private key.' }
    if ($CertificateThumbprint -and -not $Sign) { throw 'Specify -Sign together with -CertificateThumbprint; signing is always explicit.' }
    $payload = Assert-VittePackageStage -StageRoot $StageRoot -SourceRoot $SourceRoot -SkipLiveProbe:$DryRun
    $version = Get-VittePackageVersion -SourceRoot $SourceRoot
    $output = [IO.Path]::GetFullPath($OutputDirectory)
    if ($DryRun -or $WhatIfPreference) {
        Write-Output "Validated native payload: Vitte $version x64; $($payload.ModuleCount) .vitl modules."
        Write-Output ("Planned formats: " + ($Format -join ', '))
        if ($ReleaseBaseUrl) { Write-Output 'Release metadata requested; real package URLs and SHA-256 values will be used.' }
        Write-Output 'MSIX is not generated: no MSIX application identity, publisher signing certificate, or tested package deployment contract is configured.'
        exit 0
    }
    if (-not $PSCmdlet.ShouldProcess($output, 'Build Vitte Windows distribution packages')) { exit 0 }
    if (-not (Test-Path -LiteralPath $output -PathType Container)) { New-Item -ItemType Directory -Path $output -Force | Out-Null }
    $null = Assert-VitteNoReparsePath -Path $output
    if ($ReleaseBaseUrl -and (($Format -notcontains 'NSIS') -or ($Format -notcontains 'MSI') -or ($Format -notcontains 'ZIP'))) {
        throw 'Release metadata requires NSIS, MSI and ZIP packages from the same validated build.'
    }
    $temporary = Join-Path ([IO.Path]::GetTempPath()) ('vitte-packages-' + [Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $temporary | Out-Null
    $moved = New-Object 'System.Collections.Generic.List[string]'
    try {
        $builds = @(
            @{ Name = 'NSIS'; Script = 'build-nsis.ps1' },
            @{ Name = 'MSI'; Script = 'build-msi.ps1' },
            @{ Name = 'ZIP'; Script = 'build-zip.ps1' }
        )
        $powerShell = (Get-Process -Id $PID).Path
        foreach ($build in $builds) {
            if ($Format -notcontains $build.Name) { continue }
            $scriptPath = Join-Path $PSScriptRoot $build.Script
            $arguments = @('-NoLogo', '-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', $scriptPath,
                '-StageRoot', $payload.Root, '-OutputDirectory', $temporary, '-SourceRoot', $SourceRoot)
            if ($Sign) { $arguments += @('-CertificateThumbprint', $CertificateThumbprint) }
            & $powerShell @arguments
            if ($LASTEXITCODE -ne 0) { throw "$($build.Name) package build failed with exit code $LASTEXITCODE." }
        }
        if ($ReleaseBaseUrl) {
            $metadataScript = Join-Path $PSScriptRoot 'build-release-metadata.ps1'
            & $powerShell '-NoLogo' '-NoProfile' '-NonInteractive' '-ExecutionPolicy' 'Bypass' '-File' $metadataScript '-OutputDirectory' $temporary '-ReleaseBaseUrl' $ReleaseBaseUrl '-SourceRoot' $SourceRoot
            if ($LASTEXITCODE -ne 0) { throw "Release metadata build failed with exit code $LASTEXITCODE." }
        } else {
            Write-Warning 'WinGet, Chocolatey and Scoop release manifests were not generated because no published HTTPS ReleaseBaseUrl was supplied.'
        }

        $newFiles = @(Get-ChildItem -LiteralPath $temporary -File -Recurse)
        if ($newFiles.Count -eq 0) { throw 'Packaging produced no output files.' }
        $destinations = New-Object 'System.Collections.Generic.List[string]'
        foreach ($file in $newFiles) {
            $relative = $file.FullName.Substring($temporary.Length).TrimStart('\')
            $destination = Join-Path $output $relative
            if (Test-Path -LiteralPath $destination) { throw "Refusing to overwrite an existing package artifact: $destination" }
            $destinations.Add($destination)
        }
        try {
            for ($index = 0; $index -lt $newFiles.Count; $index++) {
                $destination = $destinations[$index]
                $directory = Split-Path -Parent $destination
                if (-not (Test-Path -LiteralPath $directory -PathType Container)) { New-Item -ItemType Directory -Path $directory -Force | Out-Null }
                Move-Item -LiteralPath $newFiles[$index].FullName -Destination $destination
                $moved.Add($destination)
            }
        } catch {
            foreach ($path in $moved) { Remove-Item -LiteralPath $path -Force -ErrorAction SilentlyContinue }
            throw
        }
    } finally { Remove-Item -LiteralPath $temporary -Recurse -Force -ErrorAction SilentlyContinue }
    Write-Output "Vitte Windows package build completed: $output"
    exit 0
} catch {
    [Console]::Error.WriteLine(('Vitte Windows package build blocked: ' + $_.Exception.Message))
    exit 3
}
