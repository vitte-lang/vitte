[CmdletBinding(SupportsShouldProcess = $true, ConfirmImpact = 'Medium')]
param(
    [Parameter(Mandatory = $true)][string]$BuildRoot,
    [string]$SourceRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..')),
    [string]$StageRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..\dist\windows\payload')),
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2.0
. (Join-Path $PSScriptRoot '..\packaging\common.ps1')

try {
    $build = [IO.Path]::GetFullPath($BuildRoot).TrimEnd('\')
    $source = [IO.Path]::GetFullPath($SourceRoot).TrimEnd('\')
    $destination = [IO.Path]::GetFullPath($StageRoot).TrimEnd('\')
    if (-not (Test-Path -LiteralPath $build -PathType Container)) { throw "Windows native build directory not found: $build" }
    $null = Assert-VitteNoReparsePath -Path $build
    foreach ($relative in @('bin\vittec.exe', 'bin\vitte.ps1', 'bin\qbe.exe', 'windows-validation.json', 'licenses\QBE-LICENSE')) {
        if (-not (Test-Path -LiteralPath (Join-Path $build $relative) -PathType Leaf)) { throw "Native Windows build output is missing: $relative" }
    }
    $version = Get-VittePackageVersion -SourceRoot $source
    $sourceRevision = Get-VitteCleanSourceRevision -SourceRoot $source
    $validation = Get-Content -LiteralPath (Join-Path $build 'windows-validation.json') -Raw | ConvertFrom-Json
    if ($validation.source_revision -ne $sourceRevision) { throw 'The native build report does not match the clean checked-out source revision.' }
    if (Test-Path -LiteralPath $destination) { throw "Refusing to overwrite an existing payload stage: $destination" }
    if ($DryRun -or $WhatIfPreference) {
        Write-Output "Would stage Vitte $version x64 from $build to $destination."
        exit 0
    }
    if (-not $PSCmdlet.ShouldProcess($destination, 'Create a validated Windows Vitte package payload')) { exit 0 }

    $parent = Split-Path -Parent $destination
    if (-not (Test-Path -LiteralPath $parent -PathType Container)) { New-Item -ItemType Directory -Path $parent -Force | Out-Null }
    $temporary = Join-Path $parent ('.vitte-stage-' + [Guid]::NewGuid().ToString('N'))
    try {
        New-Item -ItemType Directory -Path $temporary | Out-Null
        foreach ($directory in @('bin', 'lib\vitte\runtime', 'lib\vitte\package', 'share\vitte\common', 'share\vitte\installer', 'share\licenses', 'share\docs', 'share\examples', 'share\source')) {
            New-Item -ItemType Directory -Path (Join-Path $temporary $directory) -Force | Out-Null
        }
        $sourceArchive = Join-Path $temporary ("share\source\Vitte-{0}-source.zip" -f $version)
        $git = Get-Command 'git.exe', 'git' -ErrorAction SilentlyContinue | Select-Object -First 1
        & $git.Source '-C' $source 'archive' '--format=zip' ("--prefix=Vitte-{0}-source/" -f $version) '-o' $sourceArchive $sourceRevision
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $sourceArchive -PathType Leaf)) { throw 'Could not archive the exact tracked Vitte source revision.' }
        foreach ($relative in @('bin\vittec.exe', 'bin\vitte.ps1', 'bin\qbe.exe')) {
            Copy-Item -LiteralPath (Join-Path $build $relative) -Destination (Join-Path $temporary $relative)
        }
        Copy-Item -LiteralPath (Join-Path $build 'windows-validation.json') -Destination (Join-Path $temporary 'share\vitte\windows-validation.json')
        Copy-Item -LiteralPath (Join-Path $build 'licenses\QBE-LICENSE') -Destination (Join-Path $temporary 'share\licenses\QBE-LICENSE')
        foreach ($relative in @('rt\vitte.c', 'rt\vitte.h')) {
            Copy-Item -LiteralPath (Join-Path $source $relative) -Destination (Join-Path $temporary ('lib\vitte\runtime\' + [IO.Path]::GetFileName($relative)))
        }
        Copy-Item -LiteralPath (Join-Path $source 'package\README.md') -Destination (Join-Path $temporary 'lib\vitte\package\README.md')
        Copy-Item -LiteralPath (Join-Path $source 'STDLIB.md') -Destination (Join-Path $temporary 'lib\vitte\package\STDLIB.md')
        $sourceStd = Join-Path $source 'package'
        foreach ($module in (Get-ChildItem -LiteralPath $sourceStd -Filter '*.vitl' -File -Recurse)) {
            $relative = $module.FullName.Substring($sourceStd.Length).TrimStart('\')
            $target = Join-Path (Join-Path $temporary 'lib\vitte\package') $relative
            $targetParent = Split-Path -Parent $target
            if (-not (Test-Path -LiteralPath $targetParent -PathType Container)) { New-Item -ItemType Directory -Path $targetParent -Force | Out-Null }
            Copy-Item -LiteralPath $module.FullName -Destination $target
        }
        Copy-Item -LiteralPath (Join-Path $source 'README.md') -Destination (Join-Path $temporary 'share\vitte\README.md')
        Copy-Item -LiteralPath (Join-Path $source 'STDLIB.md') -Destination (Join-Path $temporary 'share\docs\STDLIB.md')
        Copy-Item -LiteralPath (Join-Path $source 'LICENSE') -Destination (Join-Path $temporary 'share\licenses\LICENSE')
        Copy-Item -LiteralPath (Join-Path $source 'COPYING') -Destination (Join-Path $temporary 'share\licenses\COPYING')
        Copy-Item -LiteralPath (Join-Path $source 'rt\COPYING') -Destination (Join-Path $temporary 'share\licenses\runtime-COPYING')
        Get-ChildItem -LiteralPath (Join-Path $source 'docs') -Force | Copy-Item -Destination (Join-Path $temporary 'share\docs') -Recurse
        Get-ChildItem -LiteralPath (Join-Path $source 'examples') -Force | Copy-Item -Destination (Join-Path $temporary 'share\examples') -Recurse
        foreach ($scriptName in @('common.ps1', 'install.ps1', 'uninstall.ps1', 'dependencies.ps1', 'verify.ps1', 'update.ps1', 'repair.ps1')) {
            Copy-Item -LiteralPath (Join-Path $script:VitteWindowsInstallerRoot $scriptName) -Destination (Join-Path $temporary ('share\vitte\installer\' + $scriptName))
        }
        foreach ($scriptName in @('configure-install.ps1', 'preflight-install.ps1')) {
            Copy-Item -LiteralPath (Join-Path $script:VittePackagingRoot $scriptName) -Destination (Join-Path $temporary ('share\vitte\installer\' + $scriptName))
        }
        Copy-Item -LiteralPath (Join-Path $script:VittePackagingRoot 'install-payload.ps1') -Destination (Join-Path $temporary 'share\vitte\installer\install-payload.ps1')
        [IO.File]::WriteAllText((Join-Path $temporary 'share\vitte\common\version'), $version + [Environment]::NewLine, [Text.Encoding]::ASCII)
        New-VittePackageInstallManifest -StageRoot $temporary -Version $version | Out-Null
        $null = Assert-VittePackageStage -StageRoot $temporary -SourceRoot $source
        Move-Item -LiteralPath $temporary -Destination $destination
        Write-Output "Staged and verified Vitte $version x64 payload at $destination."
    } finally {
        if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Recurse -Force -ErrorAction SilentlyContinue }
    }
    exit 0
} catch {
    [Console]::Error.WriteLine(('Vitte Windows payload staging failed: ' + $_.Exception.Message))
    exit 3
}
