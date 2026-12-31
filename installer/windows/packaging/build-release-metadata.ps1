[CmdletBinding(SupportsShouldProcess = $true)]
param(
    [Parameter(Mandatory = $true)][string]$OutputDirectory,
    [Parameter(Mandatory = $true)][string]$ReleaseBaseUrl,
    [string]$SourceRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..')),
    [switch]$DryRun
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2.0
. (Join-Path $PSScriptRoot 'common.ps1')
try {
    $base = Assert-VitteReleaseBaseUrl -BaseUrl $ReleaseBaseUrl
    $version = Get-VittePackageVersion -SourceRoot $SourceRoot
    $packageVersion = if ($version -match '^(\d+)\.\d+_(\d+)\.(\d+)$') { '{0}.{1}.{2}' -f $Matches[1], $Matches[2], $Matches[3] } else { $version }
    $baseUri = [Uri]$base
    $releaseSegment = $baseUri.AbsolutePath.TrimEnd('/').Split('/')[-1]
    if ($releaseSegment -notin @($version, ('v' + $version))) {
        throw "Release base URL must identify this exact repository version: $version or v$version."
    }
    $output = [IO.Path]::GetFullPath($OutputDirectory)
    $setupName = "Vitte-$version-Setup-x64.exe"
    $msiName = "Vitte-$version-x64.msi"
    $zipName = "Vitte-$version-portable-x64.zip"
    foreach ($name in @($setupName, $msiName, $zipName)) {
        if (-not (Test-Path -LiteralPath (Join-Path $output $name) -PathType Leaf)) { throw "Cannot create release manifests before the real package exists: $name" }
    }
    $setupHash = (Get-FileHash -LiteralPath (Join-Path $output $setupName) -Algorithm SHA256).Hash.ToLowerInvariant()
    $msiHash = (Get-FileHash -LiteralPath (Join-Path $output $msiName) -Algorithm SHA256).Hash.ToLowerInvariant()
    $zipHash = (Get-FileHash -LiteralPath (Join-Path $output $zipName) -Algorithm SHA256).Hash.ToLowerInvariant()
    $plannedWingetRoot = Join-Path $output (Join-Path 'winget\manifests\v\VitteFoundation\Vitte' $version)
    foreach ($plannedPath in @(
        (Join-Path $plannedWingetRoot 'VitteFoundation.Vitte.yaml'),
        (Join-Path $plannedWingetRoot 'VitteFoundation.Vitte.locale.en-US.yaml'),
        (Join-Path $plannedWingetRoot 'VitteFoundation.Vitte.installer.yaml'),
        (Join-Path $output 'scoop\vitte.json'),
        (Join-Path $output "vitte.$packageVersion.nupkg")
    )) { if (Test-Path -LiteralPath $plannedPath) { throw "Refusing to overwrite existing release metadata: $plannedPath" } }
    $chocoTool = Get-Command 'choco.exe', 'choco' -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $chocoTool) { throw 'Chocolatey CLI (choco pack) is required to produce a real .nupkg.' }
    if ($DryRun -or $WhatIfPreference) {
        Write-Output "Would write WinGet, Chocolatey and Scoop release metadata for Vitte $version using checksums from built packages."
        exit 0
    }
    if (-not $PSCmdlet.ShouldProcess($output, 'Generate release manifests and Chocolatey package')) { exit 0 }

    $wingetRoot = Join-Path $output (Join-Path 'winget\manifests\v\VitteFoundation\Vitte' $version)
    if (-not (Test-Path -LiteralPath $wingetRoot)) { New-Item -ItemType Directory -Path $wingetRoot -Force | Out-Null }
    $manifestVersion = '1.28.0'
# yaml-language-server headers are required by the community repository schema.
    $commonVersion = ('# yaml-language-server: $schema=https://aka.ms/winget-manifest.version.{0}.schema.json' -f $manifestVersion) + [Environment]::NewLine + @"
PackageIdentifier: VitteFoundation.Vitte
PackageVersion: $packageVersion
DefaultLocale: en-US
ManifestType: version
ManifestVersion: $manifestVersion
"@
    $commonLocale = ('# yaml-language-server: $schema=https://aka.ms/winget-manifest.defaultLocale.{0}.schema.json' -f $manifestVersion) + [Environment]::NewLine + @"
PackageIdentifier: VitteFoundation.Vitte
PackageVersion: $packageVersion
PackageLocale: en-US
Publisher: VitteFoundation
PackageName: Vitte
License: GPL-3.0-only AND LicenseRef-VFPL-1.0
LicenseUrl: https://vitte-lang.org/license/
ShortDescription: Native compiler and runtime for the Vitte language.
PackageUrl: https://vitte-lang.org/
ManifestType: defaultLocale
ManifestVersion: $manifestVersion
"@
    $installerManifest = ('# yaml-language-server: $schema=https://aka.ms/winget-manifest.installer.{0}.schema.json' -f $manifestVersion) + [Environment]::NewLine + @"
PackageIdentifier: VitteFoundation.Vitte
PackageVersion: $packageVersion
Installers:
  - Architecture: x64
    InstallerType: nullsoft
    Scope: user
    InstallerUrl: $base/$setupName
    InstallerSha256: $setupHash
    InstallerSwitches:
      Silent: /S
      SilentWithProgress: /S
  - Architecture: x64
    InstallerType: msi
    Scope: machine
    InstallerUrl: $base/$msiName
    InstallerSha256: $msiHash
    InstallerSwitches:
      Silent: /qn /norestart
      SilentWithProgress: /qb /norestart
ManifestType: installer
ManifestVersion: $manifestVersion
"@
    [IO.File]::WriteAllText((Join-Path $wingetRoot 'VitteFoundation.Vitte.yaml'), $commonVersion + [Environment]::NewLine, [Text.UTF8Encoding]::new($false))
    [IO.File]::WriteAllText((Join-Path $wingetRoot 'VitteFoundation.Vitte.locale.en-US.yaml'), $commonLocale + [Environment]::NewLine, [Text.UTF8Encoding]::new($false))
    [IO.File]::WriteAllText((Join-Path $wingetRoot 'VitteFoundation.Vitte.installer.yaml'), $installerManifest + [Environment]::NewLine, [Text.UTF8Encoding]::new($false))

    $scoopRoot = Join-Path $output 'scoop'
    if (-not (Test-Path -LiteralPath $scoopRoot)) { New-Item -ItemType Directory -Path $scoopRoot -Force | Out-Null }
    $scoop = [ordered]@{
        version = $packageVersion
        description = 'Native compiler and runtime for the Vitte language.'
        homepage = 'https://vitte-lang.org/'
        license = 'GPL-3.0-only AND LicenseRef-VFPL-1.0'
        architecture = [ordered]@{ '64bit' = [ordered]@{
            url = "$base/$zipName"
            hash = $zipHash
            extract_dir = "Vitte-$version-portable-x64"
            bin = 'bin\vitte.ps1'
        } }
        checkver = [ordered]@{ github = 'https://github.com/vitte-lang/vitte-core' }
        autoupdate = [ordered]@{ architecture = [ordered]@{ '64bit' = [ordered]@{
            url = ('__BASE__/Vitte-$version-portable-x64.zip').Replace('__BASE__', $base)
        } } }
    }
    $scoopRootFile = Join-Path $scoopRoot 'vitte.json'
    [IO.File]::WriteAllText($scoopRootFile, ($scoop | ConvertTo-Json -Depth 10) + [Environment]::NewLine, [Text.UTF8Encoding]::new($false))

    $chocoRoot = Join-Path ([IO.Path]::GetTempPath()) ('vitte-choco-' + [Guid]::NewGuid().ToString('N'))
    $tools = Join-Path $chocoRoot 'tools'
    New-Item -ItemType Directory -Path $tools -Force | Out-Null
    try {
        $nuspec = @"
<?xml version="1.0"?>
<package xmlns="http://schemas.microsoft.com/packaging/2015/06/nuspec.xsd">
  <metadata>
    <id>vitte</id>
    <version>$packageVersion</version>
    <title>Vitte</title>
    <authors>VitteFoundation</authors>
    <owners>VitteFoundation</owners>
    <projectUrl>https://vitte-lang.org/</projectUrl>
    <licenseUrl>https://vitte-lang.org/license/</licenseUrl>
    <requireLicenseAcceptance>true</requireLicenseAcceptance>
    <description>Native compiler and runtime for the Vitte language.</description>
    <tags>compiler language vitte</tags>
  </metadata>
</package>
"@
        [IO.File]::WriteAllText((Join-Path $chocoRoot 'vitte.nuspec'), $nuspec + [Environment]::NewLine, [Text.UTF8Encoding]::new($false))
        $chocoInstall = @'
$ErrorActionPreference = 'Stop'
$packageArgs = @{
    packageName = 'vitte'
    fileType = 'exe'
    url = '__BASE__/__SETUP__'
    checksum = '__HASH__'
    checksumType = 'sha256'
    silentArgs = '/S'
    validExitCodes = @(0, 3010)
}
Install-ChocolateyPackage @packageArgs
'@
        $chocoInstall = $chocoInstall.Replace('__BASE__', $base).Replace('__SETUP__', $setupName).Replace('__HASH__', $setupHash)
        [IO.File]::WriteAllText((Join-Path $tools 'chocolateyInstall.ps1'), $chocoInstall + [Environment]::NewLine, [Text.UTF8Encoding]::new($false))
        $chocoUninstall = @'
$ErrorActionPreference = 'Stop'
$keys = @(@{ Path = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Vitte'; Scope = 'User' })
foreach ($item in $keys) {
    $entry = Get-ItemProperty -LiteralPath $item.Path -ErrorAction SilentlyContinue
    if (-not $entry -or $entry.DisplayName -ne 'Vitte' -or -not $entry.InstallLocation) { continue }
    $uninstaller = Join-Path ([string]$entry.InstallLocation) 'uninstall.exe'
    if (-not (Test-Path -LiteralPath $uninstaller -PathType Leaf)) { continue }
    & $uninstaller '/S' ("/SCOPE={0}" -f $item.Scope)
    if ($LASTEXITCODE -ne 0) { throw "Vitte uninstaller failed with exit code $LASTEXITCODE." }
}
'@
        [IO.File]::WriteAllText((Join-Path $tools 'chocolateyUninstall.ps1'), $chocoUninstall + [Environment]::NewLine, [Text.UTF8Encoding]::new($false))
        & $chocoTool.Source 'pack' (Join-Path $chocoRoot 'vitte.nuspec') '--outputdirectory' $output
        if ($LASTEXITCODE -ne 0) { throw "Chocolatey pack failed with exit code $LASTEXITCODE." }
    } finally { Remove-Item -LiteralPath $chocoRoot -Recurse -Force -ErrorAction SilentlyContinue }
    $nupkg = Join-Path $output "vitte.$packageVersion.nupkg"
    if (-not (Test-Path -LiteralPath $nupkg -PathType Leaf)) { throw 'Chocolatey pack did not create its expected .nupkg.' }
    Write-VitteSha256 -Path $nupkg | Out-Null
    Write-Output "Generated release metadata and Chocolatey package in $output."
    exit 0
} catch {
    [Console]::Error.WriteLine(('Release metadata generation blocked: ' + $_.Exception.Message))
    exit 3
}
