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
    $msiVersion = ConvertTo-VitteMsiVersion -Version $version
    $tool = Get-Command 'wix.exe', 'wix' -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $tool) { throw 'WiX v4/v5 CLI (wix build) was not found. Use an installed, licensed WiX toolchain.' }
    $toolVersion = (& $tool.Source --version 2>&1 | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $toolVersion -notmatch '(^|[^0-9])5\.0\.2([^0-9]|$)') { throw "These MSI sources require WiX CLI 5.0.2; found '$toolVersion'." }
    $uiExtension = (& $tool.Source 'extension' 'list' 2>&1 | Out-String)
    if ($uiExtension -notmatch 'WixToolset\.UI\.wixext\s+5\.0\.2') { throw 'WiX UI extension 5.0.2 is required in the local extension cache. Add it with wix extension add -g WixToolset.UI.wixext/5.0.2.' }
    $output = [IO.Path]::GetFullPath($OutputDirectory)
    $artifact = Join-Path $output ("Vitte-{0}-x64.msi" -f $version)
    if (Test-Path -LiteralPath $artifact) { throw "Refusing to overwrite an existing package artifact: $artifact" }
    if ($DryRun -or $WhatIfPreference) {
        Write-Output "Would compile the validated WiX MSI: $artifact"
        exit 0
    }
    if (-not $PSCmdlet.ShouldProcess($artifact, 'Compile the Vitte WiX MSI')) { exit 0 }
    if (-not (Test-Path -LiteralPath $output -PathType Container)) { New-Item -ItemType Directory -Path $output -Force | Out-Null }
    $product = Join-Path $PSScriptRoot '..\msi\Product.wxs'
    $components = Join-Path $PSScriptRoot '..\msi\Components.wxs'
    $licenseText = (Get-Content -LiteralPath (Join-Path $payload.Root 'share\licenses\COPYING') -Raw) + [Environment]::NewLine + (Get-Content -LiteralPath (Join-Path $payload.Root 'share\licenses\LICENSE') -Raw)
    $temporary = Join-Path ([IO.Path]::GetTempPath()) ('vitte-wix-' + [Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $temporary | Out-Null
    try {
        $licenseRtf = Join-Path $temporary 'license.rtf'
        [IO.File]::WriteAllText($licenseRtf, (ConvertTo-VitteRtf -Text $licenseText), [Text.Encoding]::ASCII)
        & $tool.Source 'build' $product $components '-arch' 'x64' '-ext' 'WixToolset.UI.wixext/5.0.2' '-d' ("StageRoot=$($payload.Root)") '-d' ("MsiVersion=$msiVersion") '-d' ("LicenseRtf=$licenseRtf") '-o' $artifact
        if ($LASTEXITCODE -ne 0) { throw "WiX build failed with exit code $LASTEXITCODE." }
        if (-not (Test-Path -LiteralPath $artifact -PathType Leaf)) { throw 'WiX returned success but did not create its MSI output.' }
        if ($CertificateThumbprint) { Invoke-VitteAuthenticodeSigning -Paths @($artifact) -CertificateThumbprint $CertificateThumbprint }
        Write-VitteSha256 -Path $artifact | Out-Null
        Write-Output "Built WiX MSI: $artifact"
    } finally { Remove-Item -LiteralPath $temporary -Recurse -Force -ErrorAction SilentlyContinue }
    exit 0
} catch {
    [Console]::Error.WriteLine(('MSI package build blocked: ' + $_.Exception.Message))
    exit 3
}
