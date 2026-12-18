[CmdletBinding(SupportsShouldProcess = $true)]
param(
    [Parameter(Mandatory = $true)][string]$Payload,
    [Parameter(Mandatory = $true)][string]$Prefix,
    [Parameter(Mandatory = $true)][ValidateSet('User', 'Machine')][string]$Scope,
    [switch]$DryRun,
    [switch]$Silent,
    [switch]$Yes,
    [switch]$Update,
    [switch]$ExcludeDocumentation,
    [switch]$ExcludeExamples,
    [switch]$PowerShellUninstaller,
    [switch]$NsisUninstaller,
    [string]$LogPath
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2.0
$windowsCommon = Join-Path $PSScriptRoot '..\common.ps1'
if (-not (Test-Path -LiteralPath $windowsCommon -PathType Leaf)) { $windowsCommon = Join-Path $PSScriptRoot 'common.ps1' }
. $windowsCommon

function ConvertTo-VitteWindowsArgument {
    param([Parameter(Mandatory = $true)][string]$Value)
    $builder = New-Object System.Text.StringBuilder
    $null = $builder.Append('"')
    $slashes = 0
    foreach ($character in $Value.ToCharArray()) {
        if ($character -eq [char]92) { $slashes++; continue }
        if ($character -eq [char]34) {
            for ($i = 0; $i -lt (2 * $slashes + 1); $i++) { $null = $builder.Append([char]92) }
            $null = $builder.Append([char]34)
        } else {
            for ($i = 0; $i -lt $slashes; $i++) { $null = $builder.Append([char]92) }
            $null = $builder.Append($character)
        }
        $slashes = 0
    }
    for ($i = 0; $i -lt (2 * $slashes); $i++) { $null = $builder.Append([char]92) }
    $null = $builder.Append('"')
    return $builder.ToString()
}

function Invoke-VitteChildPowerShell {
    param([Parameter(Mandatory = $true)][string]$ScriptPath, [Parameter(Mandatory = $true)][string[]]$Arguments)
    $exeName = if ($PSVersionTable.PSEdition -eq 'Core') { 'pwsh.exe' } else { 'powershell.exe' }
    $exePath = Join-Path $PSHOME $exeName
    if (-not (Test-Path -LiteralPath $exePath -PathType Leaf)) { throw "PowerShell executable is missing: $exePath" }
    $allArguments = @('-NoLogo', '-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', $ScriptPath) + $Arguments
    $quoted = @($allArguments | ForEach-Object { ConvertTo-VitteWindowsArgument -Value ([string]$_) })
    $info = New-Object System.Diagnostics.ProcessStartInfo
    $info.FileName = $exePath
    $info.Arguments = [string]::Join(' ', $quoted)
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $process = New-Object System.Diagnostics.Process
    $process.StartInfo = $info
    if (-not $process.Start()) { throw "Could not start PowerShell: $exePath" }
    $stdoutTask = $process.StandardOutput.ReadToEndAsync()
    $stderrTask = $process.StandardError.ReadToEndAsync()
    $process.WaitForExit()
    $stdout = $stdoutTask.Result
    $stderr = $stderrTask.Result
    if ($stdout) {
        try { Write-VitteLog -Message ("configuration helper: " + $stdout.TrimEnd()) }
        catch { Write-Output $stdout.TrimEnd() }
    }
    if ($stderr) {
        try { Write-VitteLog -Level ERROR -Message ("configuration helper: " + $stderr.TrimEnd()) }
        catch { [Console]::Error.WriteLine($stderr.TrimEnd()) }
    }
    if ($process.ExitCode -ne 0) { throw "The installation configuration helper failed with exit code $($process.ExitCode)." }
}

function Assert-VitteInstallPayload {
    param([Parameter(Mandatory = $true)][string]$Root, [switch]$SkipLiveProbe)
    if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT -or -not [Environment]::Is64BitOperatingSystem) {
        throw 'A native Vitte payload requires 64-bit Windows.'
    }
    $hostArchitecture = if ($env:PROCESSOR_ARCHITEW6432) { $env:PROCESSOR_ARCHITEW6432 } else { $env:PROCESSOR_ARCHITECTURE }
    if ($hostArchitecture -notin @('AMD64', 'x64')) { throw "This payload supports only validated x86_64 Windows hosts; detected '$hostArchitecture'." }
    $required = @(
        'bin\vittec.exe', 'bin\vitte.ps1', 'bin\qbe.exe',
        'lib\vitte\runtime\vitte.c', 'lib\vitte\runtime\vitte_io.c', 'lib\vitte\runtime\vitte.h',
        'lib\vitte\package\README.md', 'lib\vitte\package\io\README.md', 'lib\vitte\package\STDLIB.md',
        'share\vitte\windows-validation.json', 'share\vitte\install-manifest.json',
        'share\vitte\installer\common.ps1', 'share\vitte\installer\uninstall.ps1',
        'share\vitte\installer\configure-install.ps1', 'share\vitte\installer\install-payload.ps1',
        'share\licenses\COPYING', 'share\licenses\QBE-LICENSE'
    )
    foreach ($relative in $required) {
        if (-not (Test-Path -LiteralPath (Join-Path $Root $relative) -PathType Leaf)) { throw "Native Vitte payload file is missing: $relative" }
    }
    $modulesRoot = Join-Path $Root 'lib\vitte\package'
    if (-not (Test-Path -LiteralPath $modulesRoot -PathType Container) -or @(Get-ChildItem -LiteralPath $modulesRoot -Filter '*.vitl' -File -Recurse).Count -eq 0) {
        throw 'The payload has no Vitte .vitl modules.'
    }
    $manifest = Get-VitteManifest -Prefix $Root
    $paths = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
    foreach ($entry in @($manifest.files)) {
        if (-not $paths.Add([string]$entry.path)) { throw "The package manifest contains a duplicate path: $($entry.path)" }
    }
    Test-VitteOwnedFiles -Prefix $Root -Manifest $manifest | Out-Null
    $version = [string]$manifest.version
    if ($version -notmatch '^(?:\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?(?:\+[0-9A-Za-z.-]+)?|\d+\.\d+_\d+\.\d+)$') { throw "Invalid package version in manifest: $version" }
    $validation = Get-Content -LiteralPath (Join-Path $Root 'share\vitte\windows-validation.json') -Raw | ConvertFrom-Json
    if ([int]$validation.schema_version -ne 1 -or $validation.product -ne 'Vitte' -or $validation.version -ne $version -or
        $validation.architecture -ne 'x86_64' -or $validation.native_windows -ne $true -or $validation.qbe_target -ne 'amd64_win') {
        throw 'The package has no matching native x86_64 Windows validation record.'
    }
    foreach ($check in @('compiler_starts', 'qbe_emits_amd64_win_assembly', 'assembler_generates_pe_coff_objects', 'linker_generates_pe', 'generated_executable_runs', 'module_imports', 'memory_runtime', 'external_calls')) {
        $property = $validation.checks.PSObject.Properties[$check]
        if (-not $property -or $property.Value -ne $true) { throw "The native end-to-end validation record is incomplete: checks.$check." }
    }
    $sourceArchives = @($manifest.files | Where-Object { ([string]$_.path) -match ('^share/source/Vitte-' + [regex]::Escape($version) + '-source\.zip$') })
    if ($sourceArchives.Count -ne 1) { throw 'The payload must include one matching source archive for the installed Vitte version.' }
    foreach ($binary in @('bin\vittec.exe', 'bin\qbe.exe')) {
        $pe = Get-VittePEInfo -Path (Join-Path $Root $binary)
        if ($pe.Architecture -ne 'x86_64') { throw "$binary is $($pe.Architecture); this payload only supports x86_64 Windows." }
    }
    $missingDependencies = @(Get-VitteMissingNativeBuildDependencies)
    if ($missingDependencies.Count -gt 0) {
        throw ('Required native build dependencies are missing: ' + ($missingDependencies -join ', ') + '. Install a compatible x64 GCC/Clang toolchain and UCRT before installing Vitte.')
    }
    if (-not $SkipLiveProbe) {
        $compiler = Join-Path $Root 'bin\vittec.exe'
        $versionOutput = (& $compiler '-v' 2>&1 | Out-String).Trim()
        if ($LASTEXITCODE -ne 0 -or $versionOutput -notmatch [regex]::Escape($version)) { throw "vittec.exe failed its version probe: $versionOutput" }
        $probe = Get-VitteQbeProbe -QbePath (Join-Path $Root 'bin\qbe.exe') -Architecture 'x86_64'
        if (-not $probe.EmitsAssembly) { throw "QBE failed its amd64_win probe: $($probe.Message)" }
    }
    return $manifest
}

function Assert-VitteInstallDestination {
    param([string]$Target, [string]$Stage, $IncomingManifest, [switch]$UpdateMode)
    $null = Assert-VitteNoReparsePath -Path $Target
    $null = Assert-VitteNoReparsePath -Path $Stage
    $targetRoot = [IO.Path]::GetPathRoot($Target)
    if ([string]::Equals($Target, $targetRoot.TrimEnd('\'), [StringComparison]::OrdinalIgnoreCase)) { throw 'Refusing to install into a drive root.' }
    $targetWithSeparator = $Target.TrimEnd('\') + '\'
    $stageWithSeparator = $Stage.TrimEnd('\') + '\'
    if ($targetWithSeparator.StartsWith($stageWithSeparator, [StringComparison]::OrdinalIgnoreCase) -or $stageWithSeparator.StartsWith($targetWithSeparator, [StringComparison]::OrdinalIgnoreCase) -or
        [string]::Equals($Target, $Stage, [StringComparison]::OrdinalIgnoreCase)) { throw 'The install prefix and payload directory must not overlap.' }

    $old = Get-VitteManifest -Prefix $Target
    if ($UpdateMode -and -not $old) { throw 'Update requires an existing Vitte install manifest.' }
    $existingUninstaller = Join-Path $Target 'uninstall.exe'
    if ($NsisUninstaller -and (Test-Path -LiteralPath $existingUninstaller -PathType Leaf) -and -not $old) {
        throw 'Refusing to overwrite an unowned uninstall.exe.'
    }
    if ($old) {
        Test-VitteOwnedFiles -Prefix $Target -Manifest $old | Out-Null
        $requestedScope = if ($Scope -eq 'Machine') { 'system' } else { 'user' }
        if ($old.scope -in @('user', 'system') -and $old.scope -ne $requestedScope) { throw 'Changing install scope requires uninstalling Vitte first.' }
        $owned = @{}
        foreach ($entry in @($old.files)) { $owned[[string]$entry.path] = ([string]$entry.sha256).ToLowerInvariant() }
    } else {
        $owned = @{}
    }
    foreach ($entry in @($IncomingManifest.files)) {
        $relative = [string]$entry.path
        $destination = Resolve-VitteManifestFile -Prefix $Target -RelativePath $relative
        if (-not (Test-Path -LiteralPath $destination)) { continue }
        if (-not $owned.ContainsKey($relative)) { throw "Refusing to overwrite an unowned file: $relative" }
        $actual = (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($actual -ne $owned[$relative]) { throw "Refusing to overwrite a modified installed file: $relative" }
    }
    return $old
}

try {
    if ($Silent -and -not $Yes -and -not $DryRun) { throw 'Silent installation requires -Yes.' }
    $log = Start-VitteLog -Path $LogPath -DryRun:$DryRun
    if ($log) { Write-VitteLog -Message ("log file: {0}" -f $log) }
    if ($Scope -eq 'Machine' -and -not (Test-VitteAdministrator) -and -not $DryRun) { throw 'Machine-scope installation requires an elevated PowerShell process.' }
    $stage = [IO.Path]::GetFullPath($Payload)
    $target = [IO.Path]::GetFullPath($Prefix)
    if ([string]::Equals($stage, [IO.Path]::GetPathRoot($stage), [StringComparison]::OrdinalIgnoreCase)) { throw 'The payload directory cannot be a drive root.' }
    if ([string]::Equals($target, [IO.Path]::GetPathRoot($target), [StringComparison]::OrdinalIgnoreCase)) { throw 'Refusing to install into a drive root.' }
    $stage = $stage.TrimEnd('\')
    $target = $target.TrimEnd('\')
    if (-not (Test-Path -LiteralPath $stage -PathType Container)) { throw "Payload directory not found: $stage" }
    $null = Assert-VitteNoReparsePath -Path $stage
    $null = Assert-VitteNoReparsePath -Path $target
    $manifest = Assert-VitteInstallPayload -Root $stage -SkipLiveProbe:$DryRun
    $selectedEntries = New-Object 'System.Collections.Generic.List[object]'
    foreach ($entry in @($manifest.files)) {
        $relative = ([string]$entry.path).Replace('\', '/')
        if ($ExcludeDocumentation -and $relative.StartsWith('share/docs/', [StringComparison]::OrdinalIgnoreCase)) { continue }
        if ($ExcludeExamples -and $relative.StartsWith('share/examples/', [StringComparison]::OrdinalIgnoreCase)) { continue }
        $selectedEntries.Add($entry)
    }
    $manifest.files = @($selectedEntries.ToArray())
    $old = Assert-VitteInstallDestination -Target $target -Stage $stage -IncomingManifest $manifest -UpdateMode:$Update
    $version = [string]$manifest.version
    if ($DryRun -or $WhatIfPreference) {
        Write-VitteLog -Message ("validated Vitte {0} x64 payload for {1} install at {2}; no files or settings changed" -f $version, $Scope, $target)
        return
    }
    if (-not $PSCmdlet.ShouldProcess($target, 'Install validated Vitte Windows payload')) { return }
    if (-not $Silent -and -not $Yes) {
        if (-not $PSCmdlet.ShouldContinue(("Install Vitte {0} for {1} at {2}?" -f $version, $Scope, $target), 'Confirm Vitte installation')) {
            throw 'Vitte installation was cancelled.'
        }
    }

    $sourceFiles = New-Object 'System.Collections.Generic.List[object]'
    foreach ($entry in @($manifest.files)) {
        $relative = [string]$entry.path
        $source = Resolve-VitteManifestFile -Prefix $stage -RelativePath $relative
        $destination = Resolve-VitteManifestFile -Prefix $target -RelativePath $relative
        $sourceFiles.Add([pscustomobject]@{ Relative = $relative; Source = $source; Destination = $destination; Hash = [string]$entry.sha256 })
    }
    $newPaths = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
    foreach ($file in $sourceFiles) { $null = $newPaths.Add($file.Relative) }
    $manifestRelative = 'share/vitte/install-manifest.json'
    $manifestDestination = Join-Path $target 'share\vitte\install-manifest.json'
    $backupRoot = Join-Path ([IO.Path]::GetTempPath()) ('vitte-install-backup-' + [Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $backupRoot | Out-Null
    $manifestToCopy = Join-Path $backupRoot 'verified-install-manifest.json'
    [IO.File]::WriteAllText($manifestToCopy, (($manifest | ConvertTo-Json -Depth 8) + [Environment]::NewLine), [Text.UTF8Encoding]::new($false))
    $backupRecords = New-Object 'System.Collections.Generic.List[object]'
    $touched = New-Object 'System.Collections.Generic.List[string]'
    $createdDirectories = New-Object 'System.Collections.Generic.List[string]'
    try {
        $missingDirectories = New-Object 'System.Collections.Generic.List[string]'
        $currentDirectory = $target
        while (-not (Test-Path -LiteralPath $currentDirectory -PathType Container)) {
            $missingDirectories.Add($currentDirectory)
            $parentDirectory = Split-Path -Parent $currentDirectory
            if (-not $parentDirectory -or $parentDirectory -eq $currentDirectory) { throw "Could not find a parent directory for: $currentDirectory" }
            $currentDirectory = $parentDirectory
        }
        foreach ($directory in @($missingDirectories.ToArray() | Select-Object -Reverse)) {
            New-Item -ItemType Directory -Path $directory -Force | Out-Null
            $createdDirectories.Add($directory)
        }
        $toBackup = New-Object 'System.Collections.Generic.List[object]'
        foreach ($file in $sourceFiles) { $toBackup.Add([pscustomobject]@{ Relative = $file.Relative; Destination = $file.Destination }) }
        $toBackup.Add([pscustomobject]@{ Relative = $manifestRelative; Destination = $manifestDestination })
        if ($old) {
            foreach ($entry in @($old.files)) {
                $relative = [string]$entry.path
                if (-not $newPaths.Contains($relative)) {
                    $toBackup.Add([pscustomobject]@{ Relative = $relative; Destination = (Resolve-VitteManifestFile -Prefix $target -RelativePath $relative) })
                }
            }
        }
        foreach ($item in $toBackup) {
            if (-not (Test-Path -LiteralPath $item.Destination -PathType Leaf)) { continue }
            $backup = Resolve-VitteManifestFile -Prefix $backupRoot -RelativePath $item.Relative
            $backupParent = Split-Path -Parent $backup
            if (-not (Test-Path -LiteralPath $backupParent -PathType Container)) { New-Item -ItemType Directory -Path $backupParent -Force | Out-Null }
            Copy-Item -LiteralPath $item.Destination -Destination $backup
            $backupRecords.Add([pscustomobject]@{ Destination = $item.Destination; Backup = $backup })
        }

        foreach ($file in $sourceFiles) {
            $actual = (Get-FileHash -LiteralPath $file.Source -Algorithm SHA256).Hash.ToLowerInvariant()
            if ($actual -ne $file.Hash.ToLowerInvariant()) { throw "Payload changed during installation: $($file.Relative)" }
            $parent = Split-Path -Parent $file.Destination
            if (-not (Test-Path -LiteralPath $parent -PathType Container)) { New-Item -ItemType Directory -Path $parent -Force | Out-Null }
            $touched.Add($file.Destination)
            Copy-Item -LiteralPath $file.Source -Destination $file.Destination -Force
        }
        if (-not (Test-Path -LiteralPath (Split-Path -Parent $manifestDestination) -PathType Container)) {
            New-Item -ItemType Directory -Path (Split-Path -Parent $manifestDestination) -Force | Out-Null
        }
        $touched.Add($manifestDestination)
        Copy-Item -LiteralPath $manifestToCopy -Destination $manifestDestination -Force
        Test-VitteOwnedFiles -Prefix $target -Manifest $manifest | Out-Null

        if ($old) {
            foreach ($entry in @($old.files)) {
                $relative = [string]$entry.path
                if ($newPaths.Contains($relative)) { continue }
                $stale = Resolve-VitteManifestFile -Prefix $target -RelativePath $relative
                if (Test-Path -LiteralPath $stale -PathType Leaf) { $touched.Add($stale); Remove-Item -LiteralPath $stale -Force }
            }
        }

        $configure = Join-Path $target 'share\vitte\installer\configure-install.ps1'
        $configureArguments = @('-Prefix', $target, '-Scope', $Scope, '-Version', $version)
        if ($PowerShellUninstaller) { $configureArguments += '-PowerShellUninstaller' }
        Invoke-VitteChildPowerShell -ScriptPath $configure -Arguments $configureArguments
        try { Write-VitteLog -Message ("installed Vitte {0} ({1}) at {2}" -f $version, $Scope, $target) } catch { }
    } catch {
        foreach ($path in @($touched | Select-Object -Unique)) { Remove-Item -LiteralPath $path -Force -ErrorAction SilentlyContinue }
        foreach ($record in $backupRecords) {
            $parent = Split-Path -Parent $record.Destination
            if (-not (Test-Path -LiteralPath $parent -PathType Container)) { New-Item -ItemType Directory -Path $parent -Force | Out-Null }
            Copy-Item -LiteralPath $record.Backup -Destination $record.Destination -Force -ErrorAction SilentlyContinue
        }
        if ($createdDirectories.Count -gt 0) {
            try {
                foreach ($directory in @($createdDirectories.ToArray() | Sort-Object { $_.Length } -Descending)) {
                    if (Test-Path -LiteralPath $directory -PathType Container -and [IO.Directory]::GetFileSystemEntries($directory).Length -eq 0) {
                        Remove-Item -LiteralPath $directory -Force -ErrorAction SilentlyContinue
                    }
                }
            } catch { }
        }
        throw
    } finally {
        if (Test-Path -LiteralPath $backupRoot -PathType Container) { Remove-Item -LiteralPath $backupRoot -Recurse -Force -ErrorAction SilentlyContinue }
    }
} catch {
    Write-VitteLog -Level ERROR -Message $_.Exception.Message
    throw
}
