[CmdletBinding(SupportsShouldProcess = $true)]
param(
    [Parameter(Mandatory = $true)][string]$StageRoot,
    [string]$OutputDirectory = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..\dist\windows')),
    [string]$SourceRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..')),
    [string]$CertificateThumbprint,
    [switch]$DryRun
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2.0
. (Join-Path $PSScriptRoot 'common.ps1')
try {
    $payload = Assert-VittePackageStage -StageRoot $StageRoot -SourceRoot $SourceRoot -SkipLiveProbe:$DryRun
    $version = Get-VittePackageVersion -SourceRoot $SourceRoot
    $tool = Get-Command 'makensis.exe', 'makensis' -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $tool) { throw 'NSIS compiler makensis was not found. Install NSIS from its official distribution, then retry.' }
    $output = [IO.Path]::GetFullPath($OutputDirectory)
    $artifact = Join-Path $output ("Vitte-{0}-Setup-x64.exe" -f $version)
    if (Test-Path -LiteralPath $artifact) { throw "Refusing to overwrite an existing package artifact: $artifact" }
    if ($DryRun -or $WhatIfPreference) {
        Write-Output "Would compile the validated NSIS installer: $artifact"
        exit 0
    }
    if (-not $PSCmdlet.ShouldProcess($artifact, 'Compile the Vitte NSIS installer')) { exit 0 }
    if (-not (Test-Path -LiteralPath $output -PathType Container)) { New-Item -ItemType Directory -Path $output -Force | Out-Null }
    $source = Join-Path $PSScriptRoot '..\nsis\vitte.nsi'
    $temporary = Join-Path ([IO.Path]::GetTempPath()) ('vitte-nsis-' + [Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $temporary | Out-Null
    try {
        $licenseText = (Get-Content -LiteralPath (Join-Path $payload.Root 'share\licenses\COPYING') -Raw) + [Environment]::NewLine + [Environment]::NewLine + (Get-Content -LiteralPath (Join-Path $payload.Root 'share\licenses\LICENSE') -Raw)
        $licenseFile = Join-Path $temporary 'Vitte-License.txt'
        [IO.File]::WriteAllText($licenseFile, $licenseText, [Text.UTF8Encoding]::new($false))
        Push-Location (Split-Path -Parent $source)
        try {
            & $tool.Source '/V3' ("/DSTAGE_ROOT=$($payload.Root)") ("/DPRODUCT_VERSION=$version") ("/DOUTPUT_FILE=$artifact") ("/DLICENSE_FILE=$licenseFile") 'vitte.nsi'
            if ($LASTEXITCODE -ne 0) { throw "makensis failed with exit code $LASTEXITCODE." }
        } finally { Pop-Location }
    } finally { Remove-Item -LiteralPath $temporary -Recurse -Force -ErrorAction SilentlyContinue }
    if (-not (Test-Path -LiteralPath $artifact -PathType Leaf)) { throw 'makensis returned success but did not create its EXE output.' }
    if ($CertificateThumbprint) { Invoke-VitteAuthenticodeSigning -Paths @($artifact) -CertificateThumbprint $CertificateThumbprint }
    Write-VitteSha256 -Path $artifact | Out-Null
    Write-Output "Built NSIS installer: $artifact"
    exit 0
} catch {
    [Console]::Error.WriteLine(('NSIS package build blocked: ' + $_.Exception.Message))
    exit 3
}
