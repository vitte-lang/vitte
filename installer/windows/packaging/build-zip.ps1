[CmdletBinding(SupportsShouldProcess = $true)]
param(
    [Parameter(Mandatory = $true)][string]$StageRoot,
    [string]$OutputDirectory = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..\dist\windows')),
    [string]$SourceRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..')),
    [switch]$DryRun
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2.0
. (Join-Path $PSScriptRoot 'common.ps1')
try {
    $payload = Assert-VittePackageStage -StageRoot $StageRoot -SourceRoot $SourceRoot -SkipLiveProbe:$DryRun
    $version = Get-VittePackageVersion -SourceRoot $SourceRoot
    $output = [IO.Path]::GetFullPath($OutputDirectory)
    $artifact = Join-Path $output ("Vitte-{0}-portable-x64.zip" -f $version)
    if (Test-Path -LiteralPath $artifact) { throw "Refusing to overwrite an existing package artifact: $artifact" }
    if ($DryRun -or $WhatIfPreference) {
        Write-Output "Would create the validated portable ZIP: $artifact"
        exit 0
    }
    if (-not $PSCmdlet.ShouldProcess($artifact, 'Create the Vitte portable ZIP')) { exit 0 }
    if (-not (Test-Path -LiteralPath $output -PathType Container)) { New-Item -ItemType Directory -Path $output -Force | Out-Null }
    $temporary = Join-Path ([IO.Path]::GetTempPath()) ('vitte-zip-' + [Guid]::NewGuid().ToString('N'))
    $archiveRoot = Join-Path $temporary ("Vitte-{0}-portable-x64" -f $version)
    try {
        New-Item -ItemType Directory -Path $archiveRoot -Force | Out-Null
        Get-ChildItem -LiteralPath $payload.Root -Force | Copy-Item -Destination $archiveRoot -Recurse -Force
        $readme = @"
Vitte portable distribution $version (Windows x64)

This archive contains the validated native compiler, runtime, QBE, documentation,
examples, and licenses. Library packages are installed separately. Extract this folder anywhere; no registry
entries or machine-wide settings are created.

An x86_64 MinGW-w64 GCC toolchain with assembler, linker and runtime libraries
is required to build native programs and is not bundled in this archive.

Open PowerShell in this folder and use:
  .\bin\vitte.ps1 check .\path\to\program.vit
  .\bin\vitte.ps1 build -o .\program.exe .\path\to\program.vit

The native compiler toolchain requirements are documented in share\vitte\README.md.
This archive does not add its bin directory to PATH.
"@
        [IO.File]::WriteAllText((Join-Path $archiveRoot 'PORTABLE-README.txt'), $readme, [Text.UTF8Encoding]::new($false))
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        [IO.Compression.ZipFile]::CreateFromDirectory($temporary, $artifact, [IO.Compression.CompressionLevel]::Optimal, $false)
    } finally {
        if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Recurse -Force -ErrorAction SilentlyContinue }
    }
    Write-VitteSha256 -Path $artifact | Out-Null
    Write-Output "Built portable ZIP: $artifact"
    exit 0
} catch {
    [Console]::Error.WriteLine(('Portable package build blocked: ' + $_.Exception.Message))
    exit 3
}
