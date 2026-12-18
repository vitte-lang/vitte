[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2.0

$script:VittePackagingRoot = $PSScriptRoot
$script:VitteWindowsInstallerRoot = Split-Path -Parent $PSScriptRoot
$script:VitteRepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
. (Join-Path $script:VitteWindowsInstallerRoot 'common.ps1')

function Get-VittePackageVersion {
    param([string]$SourceRoot = $script:VitteRepositoryRoot)
    $versionPath = Join-Path $SourceRoot 'VERSION'
    if (-not (Test-Path -LiteralPath $versionPath -PathType Leaf)) { throw "Missing release VERSION file: $versionPath" }
    $version = (Get-Content -LiteralPath $versionPath -Raw).Trim()
    if ($version -notmatch '^(?:\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?(?:\+[0-9A-Za-z.-]+)?|\d+\.\d+_\d+\.\d+)$') { throw "Invalid Vitte release version: $version" }
    return $version
}

function Get-VitteCleanSourceRevision {
    param([string]$SourceRoot = $script:VitteRepositoryRoot)
    $git = Get-Command 'git.exe', 'git' -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $git) { throw 'Git is required to bind the native payload to an exact source revision and include its corresponding source archive.' }
    $revision = (& $git.Source '-C' $SourceRoot 'rev-parse' 'HEAD' 2>&1 | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $revision -notmatch '^[a-fA-F0-9]{40,64}$') { throw "Could not read the Vitte source revision from $SourceRoot." }
    $changes = (& $git.Source '-C' $SourceRoot 'status' '--porcelain' '--untracked-files=no' 2>&1 | Out-String).Trim()
    if ($LASTEXITCODE -ne 0) { throw "Could not check the Vitte source tree state at $SourceRoot." }
    if ($changes) { throw 'Packaging requires a clean tracked source tree so the shipped source archive matches the native build.' }
    return $revision.ToLowerInvariant()
}

function ConvertTo-VitteMsiVersion {
    param([Parameter(Mandatory = $true)][string]$Version)
    if ($Version -match '^(\d+)\.\d+_(\d+)\.(\d+)$') {
        $parts = @($Matches[1], $Matches[2], $Matches[3])
        foreach ($part in $parts) {
            $number = 0
            if (-not [int]::TryParse($part, [ref]$number) -or $number -gt 65535) { throw "MSI release component is outside 0..65535: $part" }
        }
        return ($parts -join '.')
    }
    $core = ($Version -split '[-+]', 2)[0]
    $parts = @($core.Split('.'))
    if ($parts.Count -ne 3) { throw "MSI requires a three-part numeric version; got '$Version'." }
    foreach ($part in $parts) {
        $number = 0
        if (-not [int]::TryParse($part, [ref]$number) -or $number -gt 65535) { throw "MSI version component is outside 0..65535: $part" }
    }
    return ($parts -join '.')
}

function Get-VittePackageFiles {
    param([Parameter(Mandatory = $true)][string]$StageRoot)
    $fullRoot = [IO.Path]::GetFullPath($StageRoot).TrimEnd('\')
    $null = Assert-VitteNoReparsePath -Path $fullRoot
    $files = @(Get-ChildItem -LiteralPath $fullRoot -File -Recurse -Force | Sort-Object FullName)
    foreach ($file in $files) {
        if (($file.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) { throw "Reparse point is not allowed in a Vitte payload: $($file.FullName)" }
    }
    return $files
}

function New-VittePackageInstallManifest {
    param(
        [Parameter(Mandatory = $true)][string]$StageRoot,
        [Parameter(Mandatory = $true)][string]$Version,
        [string]$Scope = 'package'
    )
    $fullRoot = [IO.Path]::GetFullPath($StageRoot).TrimEnd('\')
    $manifestPath = Join-Path $fullRoot 'share\vitte\install-manifest.json'
    $manifestDirectory = Split-Path -Parent $manifestPath
    if (-not (Test-Path -LiteralPath $manifestDirectory -PathType Container)) { New-Item -ItemType Directory -Path $manifestDirectory -Force | Out-Null }
    $entries = New-Object 'System.Collections.Generic.List[object]'
    foreach ($file in (Get-VittePackageFiles -StageRoot $fullRoot)) {
        if ([string]::Equals($file.FullName, $manifestPath, [StringComparison]::OrdinalIgnoreCase)) { continue }
        $relative = $file.FullName.Substring($fullRoot.Length).TrimStart('\').Replace('\', '/')
        $hash = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
        $entries.Add([ordered]@{ path = $relative; sha256 = $hash })
    }
    if ($entries.Count -eq 0) { throw 'Refusing to create an empty Vitte package manifest.' }
    $directories = @(
        Get-ChildItem -LiteralPath $fullRoot -Directory -Recurse -Force |
            Where-Object { ($_.Attributes -band [IO.FileAttributes]::ReparsePoint) -eq 0 } |
            ForEach-Object { $_.FullName.Substring($fullRoot.Length).TrimStart('\').Replace('\', '/') } |
            Sort-Object { $_.Length } -Descending
    )
    $manifest = [ordered]@{
        schema_version = 1
        product = 'Vitte'
        version = $Version
        scope = $Scope
        files = @($entries.ToArray())
        installed_directories = $directories
        editor_integrations = @()
        modified_files = @()
        path_entries = @()
        associations = @()
        shortcuts = @()
    }
    $json = $manifest | ConvertTo-Json -Depth 8
    [IO.File]::WriteAllText($manifestPath, $json + [Environment]::NewLine, [Text.UTF8Encoding]::new($false))
    return $manifestPath
}

function Assert-VittePackageStage {
    param(
        [Parameter(Mandatory = $true)][string]$StageRoot,
        [string]$SourceRoot = $script:VitteRepositoryRoot,
        [switch]$SkipLiveProbe
    )
    if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) { throw 'Windows packages can only be validated and built on Windows.' }
    $buildArchitecture = if ($env:PROCESSOR_ARCHITEW6432) { $env:PROCESSOR_ARCHITEW6432 } else { $env:PROCESSOR_ARCHITECTURE }
    if ($buildArchitecture -notin @('AMD64', 'x64')) { throw "Windows x64 packaging requires an x86_64 build host; detected '$buildArchitecture'." }
    $root = [IO.Path]::GetFullPath($StageRoot).TrimEnd('\')
    if (-not (Test-Path -LiteralPath $root -PathType Container)) { throw "Validated Windows payload staging directory is missing: $root" }
    $null = Assert-VitteNoReparsePath -Path $root
    $packageVersion = Get-VittePackageVersion -SourceRoot $SourceRoot
    $sourceRevision = Get-VitteCleanSourceRevision -SourceRoot $SourceRoot
    $required = @(
        'bin\vittec.exe',
        'bin\vitte.ps1',
        'bin\qbe.exe',
        'lib\vitte\runtime\vitte.c',
        'lib\vitte\runtime\vitte_io.c',
        'lib\vitte\runtime\vitte.h',
        'lib\vitte\package\README.md',
        'lib\vitte\package\io\README.md',
        'lib\vitte\package\STDLIB.md',
        'share\vitte\README.md',
        'share\vitte\windows-validation.json',
        'share\vitte\install-manifest.json',
        'share\docs\platforms.md',
        'share\examples\stdlib\io_example.vit',
        'share\vitte\installer\common.ps1',
        'share\vitte\installer\install.ps1',
        'share\vitte\installer\uninstall.ps1',
        'share\vitte\installer\dependencies.ps1',
        'share\vitte\installer\verify.ps1',
        'share\vitte\installer\update.ps1',
        'share\vitte\installer\repair.ps1',
        'share\vitte\installer\install-payload.ps1',
        'share\vitte\installer\configure-install.ps1',
        'share\vitte\installer\preflight-install.ps1',
        'share\licenses\LICENSE',
        'share\licenses\COPYING',
        'share\licenses\runtime-COPYING',
        'share\licenses\QBE-LICENSE'
    )
    $required += ("share\source\Vitte-{0}-source.zip" -f $packageVersion)
    foreach ($relative in $required) {
        $path = Join-Path $root $relative
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "Required native Vitte payload file is missing: $relative" }
    }
    $modulesRoot = Join-Path $root 'lib\vitte\package'
    $modules = @(Get-ChildItem -LiteralPath $modulesRoot -Filter '*.vitl' -File -Recurse)
    if ($modules.Count -eq 0) { throw 'The payload has no .vitl modules.' }
    $sourceStd = Join-Path $SourceRoot 'package'
    if (-not (Test-Path -LiteralPath $sourceStd -PathType Container)) { throw "Source module directory is missing: $sourceStd" }
    $sourceModules = @(Get-ChildItem -LiteralPath $sourceStd -Filter '*.vitl' -File -Recurse)
    $expectedModules = @($sourceModules | ForEach-Object { $_.FullName.Substring($sourceStd.Length).TrimStart('\').Replace('\', '/') } | Sort-Object)
    $actualModules = @($modules | ForEach-Object { $_.FullName.Substring($modulesRoot.Length).TrimStart('\').Replace('\', '/') } | Sort-Object)
    if (($expectedModules -join "`n") -ne ($actualModules -join "`n")) { throw 'The staged .vitl tree does not exactly match the repository package/ tree.' }

    $compiler = Join-Path $root 'bin\vittec.exe'
    $qbe = Join-Path $root 'bin\qbe.exe'
    $compilerPe = Get-VittePEInfo -Path $compiler
    $qbePe = Get-VittePEInfo -Path $qbe
    if ($compilerPe.Architecture -ne 'x86_64' -or $qbePe.Architecture -ne 'x86_64') { throw 'Only an x86_64 Vitte compiler and x86_64 QBE PE/COFF toolchain are currently eligible for packaging.' }

    $validationPath = Join-Path $root 'share\vitte\windows-validation.json'
    $validation = Get-Content -LiteralPath $validationPath -Raw | ConvertFrom-Json
    if ([int]$validation.schema_version -ne 1 -or $validation.product -ne 'Vitte' -or $validation.architecture -ne 'x86_64' -or $validation.native_windows -ne $true -or $validation.qbe_target -ne 'amd64_win') {
        throw 'Native validation evidence does not identify a validated x86_64 Windows Vitte build.'
    }
    if ($validation.version -ne $packageVersion) { throw 'The staged native validation version does not match the repository release version.' }
    if ($validation.source_revision -ne $sourceRevision) { throw 'The staged native validation source revision does not match the clean checked-out source.' }
    foreach ($check in @('compiler_starts', 'qbe_emits_amd64_win_assembly', 'assembler_generates_pe_coff_objects', 'linker_generates_pe', 'generated_executable_runs', 'module_imports', 'memory_runtime', 'external_calls')) {
        $property = $validation.checks.PSObject.Properties[$check]
        if (-not $property -or $property.Value -ne $true) { throw "Native end-to-end validation is incomplete: checks.$check must be true." }
    }
    $manifest = Get-VitteManifest -Prefix $root
    if (-not $manifest) { throw 'A valid share/vitte/install-manifest.json is required.' }
    Test-VitteOwnedFiles -Prefix $root -Manifest $manifest | Out-Null

    if (-not $SkipLiveProbe) {
        $versionOutput = (& $compiler '-v' 2>&1 | Out-String).Trim()
        if ($LASTEXITCODE -ne 0 -or -not $versionOutput -or $versionOutput -notmatch [regex]::Escape([string]$validation.version)) { throw "Staged vittec.exe failed its version check for $($validation.version): $versionOutput" }
        $qbeResult = Get-VitteQbeProbe -QbePath $qbe -Architecture 'x86_64'
        if (-not $qbeResult.EmitsAssembly) { throw "Staged QBE failed the amd64_win output probe: $($qbeResult.Message)" }
    }
    return [pscustomobject]@{
        Root = $root
        Version = [string]$validation.version
        SourceRevision = $sourceRevision
        Architecture = 'x64'
        ModuleCount = $modules.Count
        Compiler = $compiler
        Qbe = $qbe
        Validation = $validation
    }
}

function Assert-VitteReleaseBaseUrl {
    param([Parameter(Mandatory = $true)][string]$BaseUrl)
    $uri = $null
    if (-not [Uri]::TryCreate($BaseUrl, [UriKind]::Absolute, [ref]$uri) -or $uri.Scheme -ne 'https' -or $uri.Query -or $uri.Fragment) {
        throw 'ReleaseBaseUrl must be an absolute HTTPS release directory without query or fragment.'
    }
    $officialGitHubRelease = $uri.Host -eq 'github.com' -and $uri.AbsolutePath -match '^/vitte-lang/vitte-core/releases/download/[^/]+/?$'
    $officialWebsiteRelease = $uri.Host -in @('vitte-lang.org', 'www.vitte-lang.org') -and $uri.AbsolutePath -match '^/downloads/windows/[^/]+/?$'
    if (-not ($officialGitHubRelease -or $officialWebsiteRelease)) { throw "Release URL must point to a Vitte release on its official GitHub repository or official download path: $($uri.Host)$($uri.AbsolutePath)" }
    return $BaseUrl.TrimEnd('/')
}

function Write-VitteSha256 {
    param([Parameter(Mandatory = $true)][string]$Path)
    $hash = (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
    [IO.File]::WriteAllText($Path + '.sha256', ($hash + '  ' + [IO.Path]::GetFileName($Path) + [Environment]::NewLine), [Text.Encoding]::ASCII)
    return $hash
}

function Invoke-VitteAuthenticodeSigning {
    param([string[]]$Paths, [string]$CertificateThumbprint, [string]$TimestampServer = 'http://timestamp.digicert.com')
    if (-not $CertificateThumbprint) { return }
    $thumb = $CertificateThumbprint.Replace(' ', '').ToUpperInvariant()
    $certificate = Get-ChildItem -Path 'Cert:\CurrentUser\My', 'Cert:\LocalMachine\My' -ErrorAction SilentlyContinue |
        Where-Object { $_.Thumbprint -eq $thumb -and $_.HasPrivateKey -and $_.NotAfter -gt (Get-Date) } | Select-Object -First 1
    if (-not $certificate) { throw "No usable private code-signing certificate with thumbprint $thumb is installed." }
    $signTool = Get-Command 'signtool.exe', 'signtool' -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $signTool) { throw 'Windows SDK signtool was not found; no package was signed.' }
    foreach ($path in $Paths) {
        & $signTool.Source 'sign' '/fd' 'SHA256' '/sha1' $thumb '/tr' $TimestampServer '/td' 'SHA256' $path
        if ($LASTEXITCODE -ne 0) { throw "signtool sign failed for $path (exit code $LASTEXITCODE)." }
        & $signTool.Source 'verify' '/pa' '/v' $path
        if ($LASTEXITCODE -ne 0) { throw "Authenticode verification failed for $path." }
    }
}

function ConvertTo-VitteRtf {
    param([Parameter(Mandatory = $true)][string]$Text)
    $builder = New-Object System.Text.StringBuilder
    foreach ($character in $Text.ToCharArray()) {
        $code = [int]$character
        if ($character -eq '\') { $null = $builder.Append('\\') }
        elseif ($character -eq '{') { $null = $builder.Append('\{') }
        elseif ($character -eq '}') { $null = $builder.Append('\}') }
        elseif ($character -eq "`r") { continue }
        elseif ($character -eq "`n") { $null = $builder.Append('\par '); continue }
        elseif ($code -gt 127) {
            if ($code -gt 32767) { $code -= 65536 }
            $null = $builder.Append(('\u{0}?' -f $code))
        } else { $null = $builder.Append($character) }
    }
    return ('{\rtf1\ansi\deff0{\fonttbl{\f0\fswiss Arial;}}\viewkind4\uc1\f0\fs20 ' + $builder.ToString() + '}')
}

