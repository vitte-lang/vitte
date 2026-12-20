Set-StrictMode -Version 2.0

$script:VitteLogPath = $null
$script:VitteProduct = 'Vitte'
$script:VitteUninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\Vitte'

function Get-VitteVersion {
    $versionPath = Join-Path $PSScriptRoot '..\common\version'
    if (-not (Test-Path -LiteralPath $versionPath -PathType Leaf)) {
        throw "Vitte version file is missing: $versionPath"
    }
    return (Get-Content -LiteralPath $versionPath -Raw).Trim()
}

function Start-VitteLog {
    param([string]$Path, [switch]$DryRun)
    if ($DryRun) { return $null }
    if ([string]::IsNullOrWhiteSpace($Path)) {
        if (-not [string]::IsNullOrWhiteSpace($env:VITTE_INSTALL_LOG)) {
            $Path = $env:VITTE_INSTALL_LOG
        } else {
            $Path = Join-Path ([IO.Path]::GetTempPath()) ('vitte-installer-{0}-{1}.log' -f (Get-Date -Format 'yyyyMMdd-HHmmss'), $PID)
        }
    }
    $fullPath = [IO.Path]::GetFullPath($Path)
    $null = Assert-VitteNoReparsePath -Path $fullPath
    $parent = Split-Path -Parent $fullPath
    if (-not (Test-Path -LiteralPath $parent -PathType Container)) {
        New-Item -ItemType Directory -Path $parent -Force | Out-Null
    }
    if (Test-Path -LiteralPath $fullPath) {
        if (-not (Test-Path -LiteralPath $fullPath -PathType Leaf)) { throw "Log path is not a regular file: $fullPath" }
        [IO.File]::AppendAllText($fullPath, ('{0} new installer session {1}{0}' -f [Environment]::NewLine, (Get-Date -Format 'yyyy-MM-dd HH:mm:ss zzz')), [Text.UTF8Encoding]::new($false))
    } else {
        [IO.File]::WriteAllText($fullPath, '', [Text.UTF8Encoding]::new($false))
    }
    $script:VitteLogPath = $fullPath
    return $fullPath
}

function Write-VitteLog {
    param(
        [Parameter(Mandatory = $true)][string]$Message,
        [ValidateSet('INFO', 'WARN', 'ERROR')][string]$Level = 'INFO'
    )
    $line = '[Vitte {0}] {1} {2}' -f $Level, (Get-Date -Format 'yyyy-MM-dd HH:mm:ss zzz'), $Message
    Write-Host $line
    if ($script:VitteLogPath) {
        [IO.File]::AppendAllText($script:VitteLogPath, $line + [Environment]::NewLine, [Text.UTF8Encoding]::new($false))
    }
}

function Get-VitteCommandPath {
    param([Parameter(Mandatory = $true)][string]$Name)
    $command = Get-Command -Name $Name -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $command) { return $null }
    if ($command.Source) { return [string]$command.Source }
    if ($command.Path) { return [string]$command.Path }
    if ($command.Definition) { return [string]$command.Definition }
    return $command.Name
}

function Get-VitteFirstCommand {
    param([Parameter(Mandatory = $true)][string[]]$Names)
    foreach ($name in $Names) {
        $path = Get-VitteCommandPath -Name $name
        if ($path) { return [pscustomobject]@{ Name = $name; Path = $path } }
    }
    return $null
}

function Get-VittePackageManagers {
    $managers = New-Object 'System.Collections.Generic.List[object]'
    foreach ($entry in @(
        @{ Name = 'WinGet'; Commands = @('winget.exe', 'winget') },
        @{ Name = 'Chocolatey'; Commands = @('choco.exe', 'choco') },
        @{ Name = 'Scoop'; Commands = @('scoop.cmd', 'scoop.ps1', 'scoop') }
    )) {
        $found = Get-VitteFirstCommand -Names $entry.Commands
        if ($found) { $managers.Add([pscustomobject]@{ Name = $entry.Name; Path = $found.Path }) }
    }

    $pacman = Get-VitteFirstCommand -Names @('pacman.exe', 'pacman')
    $msysRoots = New-Object 'System.Collections.Generic.List[string]'
    if ($env:MSYS2_ROOT) { $msysRoots.Add($env:MSYS2_ROOT) }
    if ($env:SystemDrive) { $msysRoots.Add((Join-Path $env:SystemDrive 'msys64')) }
    if ($env:ProgramFiles) { $msysRoots.Add((Join-Path $env:ProgramFiles 'MSYS2')) }
    if ($env:LOCALAPPDATA) { $msysRoots.Add((Join-Path $env:LOCALAPPDATA 'Programs\MSYS2')) }
    $msysPacman = $null
    foreach ($root in $msysRoots) {
        $candidate = Join-Path $root 'usr\bin\pacman.exe'
        if (Test-Path -LiteralPath $candidate -PathType Leaf) { $msysPacman = $candidate; break }
    }
    if ($msysPacman) {
        $managers.Add([pscustomobject]@{ Name = 'MSYS2/Pacman'; Path = $msysPacman })
    } elseif ($pacman -and ($env:MSYSTEM -or $pacman.Path -match '(?i)msys|mingw')) {
        $managers.Add([pscustomobject]@{ Name = 'MSYS2/Pacman'; Path = $pacman.Path })
    }
    return $managers.ToArray()
}

function Get-VitteToolchain {
    $cc = Get-VitteFirstCommand -Names @('gcc.exe', 'gcc', 'clang.exe', 'clang', 'cl.exe', 'cl')
    $make = Get-VitteFirstCommand -Names @('make.exe', 'make', 'mingw32-make.exe', 'nmake.exe', 'nmake')
    $assembler = Get-VitteFirstCommand -Names @('as.exe', 'as', 'clang.exe', 'clang')
    $linker = Get-VitteFirstCommand -Names @('ld.exe', 'ld', 'link.exe', 'link', 'clang.exe', 'clang')
    $git = Get-VitteFirstCommand -Names @('git.exe', 'git')
    $qbe = Get-VitteFirstCommand -Names @('qbe.exe', 'qbe')
    $runtimePath = if ($env:SystemRoot) { Join-Path $env:SystemRoot 'System32\ucrtbase.dll' } else { $null }
    $runtime = if ($runtimePath -and (Test-Path -LiteralPath $runtimePath -PathType Leaf)) { [pscustomobject]@{ Name = 'UCRT'; Path = $runtimePath } } else { $null }
    return [pscustomobject]@{
        Git = $git
        CCompiler = $cc
        Make = $make
        Assembler = $assembler
        Linker = $linker
        QBE = $qbe
        CRuntime = $runtime
    }
}

function Get-VitteMissingNativeBuildDependencies {
    $tools = Get-VitteToolchain
    $missing = New-Object 'System.Collections.Generic.List[string]'
    foreach ($name in @('CCompiler', 'Assembler', 'Linker', 'CRuntime')) {
        if (-not $tools.$name) { $missing.Add($name) }
    }
    return $missing.ToArray()
}

function Get-VitteQbeProbe {
    param([string]$QbePath, [string]$Architecture)
    if (-not $QbePath) { return [pscustomobject]@{ Target = $null; EmitsAssembly = $false; Message = 'QBE was not found.' } }
    if ($Architecture -ne 'x86_64') { return [pscustomobject]@{ Target = $null; EmitsAssembly = $false; Message = 'The current QBE build has no Windows target for this architecture.' } }

    $tempRoot = Join-Path ([IO.Path]::GetTempPath()) ('vitte-qbe-probe-' + [Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $tempRoot | Out-Null
    try {
        $ssaPath = Join-Path $tempRoot 'probe.ssa'
        $asmPath = Join-Path $tempRoot 'probe.s'
        $source = "export function w `$main() {`n@start`n`tret 0`n}`n"
        [IO.File]::WriteAllText($ssaPath, $source, [Text.Encoding]::ASCII)
        $processInfo = New-Object System.Diagnostics.ProcessStartInfo
        $processInfo.FileName = $QbePath
        $processInfo.Arguments = ('-t amd64_win -o "{0}" "{1}"' -f $asmPath, $ssaPath)
        $processInfo.UseShellExecute = $false
        $processInfo.CreateNoWindow = $true
        $processInfo.RedirectStandardOutput = $true
        $processInfo.RedirectStandardError = $true
        $process = New-Object System.Diagnostics.Process
        $process.StartInfo = $processInfo
        if (-not $process.Start()) { throw 'QBE process did not start.' }
        $stdoutTask = $process.StandardOutput.ReadToEndAsync()
        $stderrTask = $process.StandardError.ReadToEndAsync()
        if (-not $process.WaitForExit(15000)) {
            $process.Kill()
            $process.WaitForExit()
            return [pscustomobject]@{ Target = 'amd64_win'; EmitsAssembly = $false; Message = 'QBE Windows-target probe exceeded the 15 second timeout.' }
        }
        $null = $stdoutTask.Result
        $null = $stderrTask.Result
        $exitCode = $process.ExitCode
        if ($exitCode -eq 0 -and (Test-Path -LiteralPath $asmPath -PathType Leaf) -and (Get-Item -LiteralPath $asmPath).Length -gt 0) {
            return [pscustomobject]@{ Target = 'amd64_win'; EmitsAssembly = $true; Message = 'QBE emitted Windows x86_64 assembly; PE/COFF assembly and linking remain unverified.' }
        }
        return [pscustomobject]@{ Target = 'amd64_win'; EmitsAssembly = $false; Message = 'QBE was found but failed the amd64_win assembly probe.' }
    } catch {
        return [pscustomobject]@{ Target = 'amd64_win'; EmitsAssembly = $false; Message = ('QBE Windows-target probe could not run: ' + $_.Exception.Message) }
    } finally {
        Remove-Item -LiteralPath $tempRoot -Recurse -Force -ErrorAction SilentlyContinue
    }
}

function Test-VitteAdministrator {
    try {
        $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
        $principal = New-Object Security.Principal.WindowsPrincipal($identity)
        return $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
    } catch { return $false }
}

function Assert-VitteNoReparsePath {
    param([Parameter(Mandatory = $true)][string]$Path)
    $fullPath = [IO.Path]::GetFullPath($Path)
    $root = [IO.Path]::GetPathRoot($fullPath)
    $current = $root
    $remaining = $fullPath.Substring($root.Length).TrimStart('\')
    if ($remaining) {
        foreach ($part in $remaining.Split('\')) {
            if (-not $part) { continue }
            $current = Join-Path $current $part
            if (Test-Path -LiteralPath $current) {
                $item = Get-Item -LiteralPath $current -Force
                if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
                    throw "Refusing a reparse point in installation path: $current"
                }
            }
        }
    }
    return $fullPath
}

function Get-VitteHostInfo {
    param([switch]$SkipQbeProbe)
    $versionKey = 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion'
    $windows = Get-ItemProperty -LiteralPath $versionKey -ErrorAction SilentlyContinue
    $rawArchitecture = $env:PROCESSOR_ARCHITEW6432
    if (-not $rawArchitecture) { $rawArchitecture = $env:PROCESSOR_ARCHITECTURE }
    switch -Regex ($rawArchitecture) {
        '^(AMD64|x64)$' { $architecture = 'x86_64'; break }
        '^ARM64$' { $architecture = 'ARM64'; break }
        '^(x86|i386|i686)$' { $architecture = 'x86'; break }
        default { $architecture = [string]$rawArchitecture }
    }
    $productName = if ($windows -and $windows.PSObject.Properties['ProductName'] -and $windows.ProductName) { [string]$windows.ProductName } else { [Environment]::OSVersion.VersionString }
    $installationType = if ($windows -and $windows.PSObject.Properties['InstallationType'] -and $windows.InstallationType) { [string]$windows.InstallationType } else { 'Unknown' }
    $displayVersion = if ($windows -and $windows.PSObject.Properties['DisplayVersion'] -and $windows.DisplayVersion) { [string]$windows.DisplayVersion } elseif ($windows -and $windows.PSObject.Properties['ReleaseId'] -and $windows.ReleaseId) { [string]$windows.ReleaseId } else { '' }
    $build = if ($windows -and $windows.PSObject.Properties['CurrentBuildNumber'] -and $windows.CurrentBuildNumber) { [string]$windows.CurrentBuildNumber } else { [Environment]::OSVersion.Version.Build.ToString() }
    $edition = 'Unknown Windows version'
    if ($productName -match 'Windows Server 2016') { $edition = 'Windows Server 2016' }
    elseif ($productName -match 'Windows Server 2019') { $edition = 'Windows Server 2019' }
    elseif ($productName -match 'Windows Server 2022') { $edition = 'Windows Server 2022' }
    elseif ($productName -match 'Windows Server 2025') { $edition = 'Windows Server 2025' }
    elseif ($productName -match 'Windows 10') { $edition = 'Windows 10' }
    elseif ($productName -match 'Windows 11') { $edition = 'Windows 11' }
    if ($edition -like 'Windows Server*' -and $installationType -match 'Core') { $edition += ' Core' }

    $tools = Get-VitteToolchain
    if ($SkipQbeProbe) {
        $qbeProbe = [pscustomobject]@{ Target = $null; EmitsAssembly = $false; Message = 'Not run in dry-run mode.' }
    } else {
        $qbeProbe = Get-VitteQbeProbe -QbePath $(if ($tools.QBE) { $tools.QBE.Path } else { $null }) -Architecture $architecture
    }
    $powershellEdition = if ($PSVersionTable.ContainsKey('PSEdition') -and $PSVersionTable.PSEdition) { [string]$PSVersionTable.PSEdition } else { 'Desktop' }
    return [pscustomobject]@{
        ProductName = $productName
        Edition = $edition
        InstallationType = $installationType
        DisplayVersion = $displayVersion
        Build = $build
        Architecture = $architecture
        PowerShellVersion = [string]$PSVersionTable.PSVersion
        PowerShellEdition = $powershellEdition
        IsAdministrator = (Test-VitteAdministrator)
        PackageManagers = @(Get-VittePackageManagers)
        Toolchain = $tools
        QbeProbe = $qbeProbe
        NativeSupported = $false
        NativeStatus = 'Unsupported'
        NativeReason = 'The current compiler sources use POSIX APIs (including getopt, fmemopen, fstat, fileno, isatty and unistd.h); the build/CLI driver is a Bash script, there is no Windows build configuration, and module search paths use Unix separators. QBE amd64_win output alone does not complete a native PE/COFF build or validate the Windows ABI.'
    }
}

function Get-VitteDefaultPrefix {
    param([switch]$User, [switch]$System, [string]$Prefix)
    if ($User -and $System) { throw 'Choose only one of -User or -System.' }
    if ($Prefix) {
        if (-not [IO.Path]::IsPathRooted($Prefix)) { throw 'The custom installation prefix must be an absolute path.' }
        $resolved = [IO.Path]::GetFullPath($Prefix)
    } elseif ($System) {
        $programFiles = [Environment]::GetFolderPath([Environment+SpecialFolder]::ProgramFiles)
        if (-not $programFiles) { $programFiles = $env:ProgramFiles }
        if (-not $programFiles) { throw 'The Program Files directory could not be located.' }
        $resolved = [IO.Path]::GetFullPath((Join-Path $programFiles 'Vitte'))
    } else {
        $localAppData = [Environment]::GetFolderPath([Environment+SpecialFolder]::LocalApplicationData)
        if (-not $localAppData) { $localAppData = $env:LOCALAPPDATA }
        if (-not $localAppData) { throw 'The user LocalAppData directory could not be located.' }
        $resolved = [IO.Path]::GetFullPath((Join-Path $localAppData 'Programs\Vitte'))
    }
    $root = [IO.Path]::GetPathRoot($resolved)
    if ([string]::Equals($resolved.TrimEnd('\'), $root.TrimEnd('\'), [StringComparison]::OrdinalIgnoreCase)) {
        throw 'The installation prefix cannot be a drive root.'
    }
    $resolved = $resolved.TrimEnd('\')
    $null = Assert-VitteNoReparsePath -Path $resolved
    return $resolved
}

function Resolve-VitteManifestFile {
    param([Parameter(Mandatory = $true)][string]$Prefix, [Parameter(Mandatory = $true)][string]$RelativePath)
    $startsWithSeparator = $RelativePath.Length -gt 0 -and ($RelativePath[0] -eq '/' -or $RelativePath[0] -eq [char]92)
    if ([string]::IsNullOrWhiteSpace($RelativePath) -or $RelativePath -match '[:\x00]' -or $startsWithSeparator) {
        throw "Unsafe manifest path: $RelativePath"
    }
    $parts = $RelativePath -split '[/\\]'
    $invalidCharacters = [IO.Path]::GetInvalidFileNameChars()
    foreach ($part in $parts) {
        if ($part -eq '.' -or $part -eq '..' -or $part -eq '') { throw "Unsafe manifest path: $RelativePath" }
        if ($part.IndexOfAny($invalidCharacters) -ge 0 -or $part.EndsWith('.') -or $part.EndsWith(' ')) {
            throw "Unsafe Windows path component in manifest: $RelativePath"
        }
        if ($part -match '^(?i:CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(\..*)?$') {
            throw "Reserved Windows device name in manifest: $RelativePath"
        }
    }
    $root = [IO.Path]::GetFullPath($Prefix).TrimEnd('\')
    $target = [IO.Path]::GetFullPath((Join-Path $root ($RelativePath -replace '/', '\')))
    $rootWithSeparator = $root + '\'
    if (-not $target.StartsWith($rootWithSeparator, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Manifest path escapes install prefix: $RelativePath"
    }
    return $target
}

function Get-VitteManifest {
    param([Parameter(Mandatory = $true)][string]$Prefix)
    $manifestPath = Join-Path $Prefix 'share\vitte\install-manifest.json'
    $null = Assert-VitteNoReparsePath -Path $manifestPath
    if (-not (Test-Path -LiteralPath $manifestPath -PathType Leaf)) { return $null }
    $manifestItem = Get-Item -LiteralPath $manifestPath -Force
    if (($manifestItem.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) { throw 'Refusing a linked Vitte manifest.' }
    try { $manifest = Get-Content -LiteralPath $manifestPath -Raw -Encoding UTF8 | ConvertFrom-Json }
    catch { throw "Invalid Vitte manifest JSON: $manifestPath" }
    $productProperty = $manifest.PSObject.Properties['product']
    $schemaProperty = $manifest.PSObject.Properties['schema_version']
    $filesProperty = $manifest.PSObject.Properties['files']
    if (-not $productProperty -or -not $schemaProperty -or -not $filesProperty -or $manifest.product -ne 'Vitte' -or [int]$manifest.schema_version -ne 1 -or -not $manifest.files) {
        throw 'Refusing an invalid or foreign Vitte manifest.'
    }
    foreach ($entry in $manifest.files) {
        $pathProperty = $entry.PSObject.Properties['path']
        $hashProperty = $entry.PSObject.Properties['sha256']
        if (-not $pathProperty -or -not $hashProperty -or $entry.sha256 -notmatch '^[a-fA-F0-9]{64}$') { throw 'Invalid manifest file entry.' }
        $null = Resolve-VitteManifestFile -Prefix $Prefix -RelativePath ([string]$entry.path)
    }
    return $manifest
}

function Test-VitteOwnedFiles {
    param([Parameter(Mandatory = $true)][string]$Prefix, [Parameter(Mandatory = $true)]$Manifest)
    foreach ($entry in $Manifest.files) {
        $target = Resolve-VitteManifestFile -Prefix $Prefix -RelativePath ([string]$entry.path)
        $probe = $Prefix
        $relativeParts = ([string]$entry.path -replace '/', '\') -split '\\'
        for ($i = 0; $i -lt $relativeParts.Length; $i++) {
            $probe = Join-Path $probe $relativeParts[$i]
            if (Test-Path -LiteralPath $probe) {
                $item = Get-Item -LiteralPath $probe -Force
                if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
                    throw "Refusing linked installed path: $($entry.path)"
                }
            }
        }
        if (-not (Test-Path -LiteralPath $target -PathType Leaf)) { throw "Installed file is missing: $($entry.path)" }
        $actual = (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash
        if ($actual -ine $entry.sha256) { throw "Installed file checksum mismatch: $($entry.path)" }
    }
    return $true
}

function Get-VittePEInfo {
    param([Parameter(Mandatory = $true)][string]$Path)
    $stream = [IO.File]::Open($Path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
    $reader = [IO.BinaryReader]::new($stream)
    try {
        if ($stream.Length -lt 64 -or $reader.ReadUInt16() -ne 0x5A4D) { throw "Not a PE executable: $Path" }
        $stream.Position = 0x3c
        $peOffset = $reader.ReadInt32()
        if ($peOffset -lt 64 -or $peOffset -gt ($stream.Length - 6)) { throw "Invalid PE header offset: $Path" }
        $stream.Position = $peOffset
        if ($reader.ReadUInt32() -ne 0x00004550) { throw "PE signature is missing: $Path" }
        $machine = $reader.ReadUInt16()
        $machineName = switch ($machine) {
            0x014c { 'x86' }
            0x8664 { 'x86_64' }
            0xaa64 { 'ARM64' }
            default { 'unknown' }
        }
        return [pscustomobject]@{ Machine = $machine; Architecture = $machineName }
    } finally {
        $reader.Dispose()
        $stream.Dispose()
    }
}

function Remove-VittePathValue {
    param([string]$PathValue, [string]$ExpectedEntry)
    if (-not $PathValue -or -not $ExpectedEntry) { return $PathValue }
    $expected = [IO.Path]::GetFullPath($ExpectedEntry).TrimEnd('\')
    $kept = New-Object 'System.Collections.Generic.List[string]'
    foreach ($entry in $PathValue.Split(';')) {
        if ([string]::IsNullOrWhiteSpace($entry)) { continue }
        $candidate = $entry.Trim().Trim('"')
        $same = $false
        if ([IO.Path]::IsPathRooted($candidate)) {
            try { $same = [string]::Equals([IO.Path]::GetFullPath($candidate).TrimEnd('\'), $expected, [StringComparison]::OrdinalIgnoreCase) }
            catch { $same = $false }
        }
        if (-not $same) { $kept.Add($entry) }
    }
    return [string]::Join(';', $kept.ToArray())
}

function Write-VitteHostReport {
    param([Parameter(Mandatory = $true)]$HostInfo)
    Write-VitteLog -Message ("OS={0}; product={1}; edition={2}; installation={3}; build={4}; arch={5}; PowerShell={6} {7}; admin={8}" -f [Environment]::OSVersion.VersionString, $HostInfo.ProductName, $HostInfo.Edition, $HostInfo.InstallationType, $HostInfo.Build, $HostInfo.Architecture, $HostInfo.PowerShellEdition, $HostInfo.PowerShellVersion, $HostInfo.IsAdministrator)
    if ($HostInfo.PackageManagers.Count -gt 0) {
        foreach ($manager in $HostInfo.PackageManagers) { Write-VitteLog -Message ("package manager detected: {0} ({1})" -f $manager.Name, $manager.Path) }
    } else { Write-VitteLog -Message 'package managers detected: none' }
    foreach ($toolName in @('Git', 'CCompiler', 'Make', 'Assembler', 'Linker', 'QBE', 'CRuntime')) {
        $tool = $HostInfo.Toolchain.$toolName
        if ($tool) { Write-VitteLog -Message ("{0}: {1}" -f $tool.Name, $tool.Path) }
        else { Write-VitteLog -Message ("{0}: not found" -f $toolName) }
    }
    Write-VitteLog -Message ("QBE Windows-target probe: {0} ({1})" -f $HostInfo.QbeProbe.Message, $HostInfo.QbeProbe.Target)
    Write-VitteLog -Level WARN -Message $HostInfo.NativeReason
}

function Write-VitteWsl2Alternative {
    Write-VitteLog -Message 'WSL2 is a separate Linux environment, not native Windows support. In WSL2, clone the source into the Linux home directory and run the Linux installer:'
    Write-VitteLog -Message 'wsl --list --verbose'
    Write-VitteLog -Message 'Inside an Ubuntu WSL2 shell: git clone https://github.com/vitte-lang/vitte-core.git ~/src/vitte-core'
    Write-VitteLog -Message 'cd ~/src/vitte-core && bash installer/linux/install.sh --user'
    Write-VitteLog -Message 'This installs and runs Linux ELF programs inside WSL2; it does not produce vitte.exe.'
}
