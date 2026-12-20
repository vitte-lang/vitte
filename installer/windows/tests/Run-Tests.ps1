[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2.0

if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) {
    throw 'Windows installer tests require Windows.'
}

$windowsInstaller = Split-Path -Parent $PSScriptRoot
. (Join-Path $windowsInstaller 'common.ps1')
$script:Passed = 0
$script:TemporaryRoot = Join-Path ([IO.Path]::GetTempPath()) ('Vitte Tests é ' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $script:TemporaryRoot | Out-Null

function Assert-VitteTest {
    param([bool]$Condition, [string]$Message)
    if (-not $Condition) { throw "FAIL: $Message" }
    $script:Passed++
    Write-Host "PASS: $Message"
}

function Assert-VitteThrows {
    param([scriptblock]$Action, [string]$Message)
    $threw = $false
    try { & $Action | Out-Null } catch { $threw = $true }
    Assert-VitteTest -Condition $threw -Message $Message
}

function ConvertTo-VitteWindowsArgument {
    param([string]$Value)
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

function Invoke-VitteScriptProcess {
    param([string]$ScriptPath, [string[]]$Arguments)
    $executableName = if ($PSVersionTable.PSEdition -eq 'Core') { 'pwsh.exe' } else { 'powershell.exe' }
    $executablePath = Join-Path $PSHOME $executableName
    if (-not (Test-Path -LiteralPath $executablePath -PathType Leaf)) {
        $command = Get-Command $executableName -ErrorAction Stop
        $executablePath = $command.Source
    }
    $argumentList = @('-NoLogo', '-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', $ScriptPath) + $Arguments
    $quotedArguments = @($argumentList | ForEach-Object { ConvertTo-VitteWindowsArgument -Value ([string]$_) })
    $startInfo = New-Object System.Diagnostics.ProcessStartInfo
    $startInfo.FileName = $executablePath
    $startInfo.Arguments = [string]::Join(' ', $quotedArguments)
    $startInfo.UseShellExecute = $false
    $startInfo.CreateNoWindow = $true
    $startInfo.RedirectStandardOutput = $true
    $startInfo.RedirectStandardError = $true
    $process = New-Object System.Diagnostics.Process
    $process.StartInfo = $startInfo
    if (-not $process.Start()) { throw "Could not start PowerShell: $executablePath" }
    $stdoutTask = $process.StandardOutput.ReadToEndAsync()
    $stderrTask = $process.StandardError.ReadToEndAsync()
    $process.WaitForExit()
    return [pscustomobject]@{
        ExitCode = $process.ExitCode
        Output = $stdoutTask.Result
        ErrorOutput = $stderrTask.Result
    }
}

function New-VitteFixtureManifest {
    param([string]$Prefix, [string]$EnvironmentScope)
    $relative = 'share\docs\Résumé é space.txt'
    $filePath = Join-Path $Prefix $relative
    $parent = Split-Path -Parent $filePath
    New-Item -ItemType Directory -Path $parent -Force | Out-Null
    [IO.File]::WriteAllText($filePath, 'Vitte installer fixture', [Text.UTF8Encoding]::new($false))
    $hash = (Get-FileHash -LiteralPath $filePath -Algorithm SHA256).Hash.ToLowerInvariant()
    $manifestDirectory = Join-Path $Prefix 'share\vitte'
    New-Item -ItemType Directory -Path $manifestDirectory -Force | Out-Null
    $manifest = [ordered]@{
        schema_version = 1
        product = 'Vitte'
        version = 'test-fixture'
        scope = 'user'
        files = @([ordered]@{ path = $relative; sha256 = $hash })
    }
    if ($EnvironmentScope) {
        $manifest['environment'] = [ordered]@{ modified = $true; path_scope = $EnvironmentScope; path_entry = (Join-Path $Prefix 'bin') }
    }
    $manifestPath = Join-Path $manifestDirectory 'install-manifest.json'
    [IO.File]::WriteAllText($manifestPath, ($manifest | ConvertTo-Json -Depth 8), [Text.UTF8Encoding]::new($false))
    return [pscustomobject]@{ ManifestPath = $manifestPath; FilePath = $filePath; RelativePath = $relative }
}

try {
    $parseErrors = New-Object 'System.Collections.Generic.List[string]'
    foreach ($scriptFile in Get-ChildItem -LiteralPath $windowsInstaller -Filter '*.ps1' -File -Recurse) {
        $tokens = $null
        $errors = $null
        [System.Management.Automation.Language.Parser]::ParseFile($scriptFile.FullName, [ref]$tokens, [ref]$errors) | Out-Null
        foreach ($parseError in $errors) { $parseErrors.Add("$($scriptFile.FullName): $($parseError.Message)") }
    }
    Assert-VitteTest -Condition ($parseErrors.Count -eq 0) -Message 'all installer and test PowerShell files parse'
    if ($parseErrors.Count -gt 0) { throw ($parseErrors -join [Environment]::NewLine) }

    $packagingTests = Invoke-VitteScriptProcess -ScriptPath (Join-Path $windowsInstaller 'tests\Test-Packaging.ps1') -Arguments @()
    if ($packagingTests.ExitCode -ne 0) { throw ($packagingTests.Output + [Environment]::NewLine + $packagingTests.ErrorOutput) }
    Assert-VitteTest -Condition ($packagingTests.ExitCode -eq 0) -Message 'packaging sources pass structural and fail-closed checks'

    $hostInfo = Get-VitteHostInfo -SkipQbeProbe
    Assert-VitteTest -Condition ($hostInfo.Architecture -in @('x86_64', 'ARM64', 'x86')) -Message 'Windows process architecture is detected'
    Assert-VitteTest -Condition ($hostInfo.NativeSupported -eq $false) -Message 'native compiler support remains explicitly disabled'
    Assert-VitteTest -Condition ($null -ne $hostInfo.PackageManagers) -Message 'package manager detection returns a stable collection'
    $userPrefix = Get-VitteDefaultPrefix -User
    $expectedUserPrefix = Join-Path ([Environment]::GetFolderPath([Environment+SpecialFolder]::LocalApplicationData)) 'Programs\Vitte'
    Assert-VitteTest -Condition ([string]::Equals($userPrefix, [IO.Path]::GetFullPath($expectedUserPrefix), [StringComparison]::OrdinalIgnoreCase)) -Message 'user install prefix resolves under LocalAppData'
    $systemPrefix = Get-VitteDefaultPrefix -System
    $expectedSystemPrefix = Join-Path ([Environment]::GetFolderPath([Environment+SpecialFolder]::ProgramFiles)) 'Vitte'
    Assert-VitteTest -Condition ([string]::Equals($systemPrefix, [IO.Path]::GetFullPath($expectedSystemPrefix), [StringComparison]::OrdinalIgnoreCase)) -Message 'system install prefix resolves under Program Files'
    $armQbeProbe = Get-VitteQbeProbe -QbePath 'missing-qbe.exe' -Architecture 'ARM64'
    Assert-VitteTest -Condition (-not $armQbeProbe.EmitsAssembly -and -not $armQbeProbe.Target) -Message 'QBE probe does not claim an unsupported Windows architecture'

    $unicodePrefix = Join-Path $script:TemporaryRoot 'prefix with spaces and é'
    New-Item -ItemType Directory -Path $unicodePrefix | Out-Null
    $resolved = Resolve-VitteManifestFile -Prefix $unicodePrefix -RelativePath 'share/docs/Résumé é space.txt'
    Assert-VitteTest -Condition ($resolved.StartsWith($unicodePrefix, [StringComparison]::OrdinalIgnoreCase)) -Message 'Unicode and spaces resolve inside the install prefix'
    Assert-VitteThrows -Action { Resolve-VitteManifestFile -Prefix $unicodePrefix -RelativePath '..\outside.txt' } -Message 'manifest traversal is rejected'
    Assert-VitteThrows -Action { Resolve-VitteManifestFile -Prefix $unicodePrefix -RelativePath 'C:\outside.txt' } -Message 'absolute drive paths in manifests are rejected'
    Assert-VitteThrows -Action { Resolve-VitteManifestFile -Prefix $unicodePrefix -RelativePath 'share/AUX.txt' } -Message 'reserved Windows device names in manifests are rejected'
    Assert-VitteThrows -Action { Resolve-VitteManifestFile -Prefix $unicodePrefix -RelativePath 'share/trailing-dot.' } -Message 'Windows path components ending in a dot are rejected'
    $null = Assert-VitteNoReparsePath -Path $unicodePrefix
    Assert-VitteTest -Condition $true -Message 'ordinary install paths pass reparse-point validation'

    $pathWithVitte = 'C:\Windows;"' + (Join-Path $unicodePrefix 'bin') + '";D:\Other'
    $pathAfter = Remove-VittePathValue -PathValue $pathWithVitte -ExpectedEntry (Join-Path $unicodePrefix 'bin')
    Assert-VitteTest -Condition ($pathAfter -eq 'C:\Windows;D:\Other') -Message 'only the exact Vitte PATH entry is removed'

    $pePath = Join-Path $script:TemporaryRoot 'fixture.exe'
    $peBytes = New-Object byte[] 128
    $peBytes[0] = 0x4d; $peBytes[1] = 0x5a
    $peBytes[0x3c] = 0x40
    $peBytes[0x40] = 0x50; $peBytes[0x41] = 0x45
    $peBytes[0x44] = 0x64; $peBytes[0x45] = 0x86
    [IO.File]::WriteAllBytes($pePath, $peBytes)
    $pe = Get-VittePEInfo -Path $pePath
    Assert-VitteTest -Condition ($pe.Architecture -eq 'x86_64') -Message 'PE/COFF machine field is decoded'

    $verifyPrefix = Join-Path $script:TemporaryRoot 'verify fixture'
    $verifyFixture = New-VitteFixtureManifest -Prefix $verifyPrefix -EnvironmentScope ''
    $verifyResult = Invoke-VitteScriptProcess -ScriptPath (Join-Path $windowsInstaller 'verify.ps1') -Arguments @('-ManifestOnly', '-Prefix', $verifyPrefix, '-DryRun')
    if ($verifyResult.ExitCode -ne 0) {
        throw ("Manifest-only verification failed with exit code {0}.{1}{2}{1}{3}" -f $verifyResult.ExitCode, [Environment]::NewLine, $verifyResult.Output, $verifyResult.ErrorOutput)
    }
    Assert-VitteTest -Condition ($verifyResult.ExitCode -eq 0) -Message 'manifest-only verification accepts correct SHA-256 checksums'
    Assert-VitteTest -Condition (Test-Path -LiteralPath $verifyFixture.FilePath -PathType Leaf) -Message 'manifest verification leaves installed files untouched'
    [IO.File]::WriteAllText($verifyFixture.FilePath, 'checksum mismatch', [Text.UTF8Encoding]::new($false))
    $badVerifyResult = Invoke-VitteScriptProcess -ScriptPath (Join-Path $windowsInstaller 'verify.ps1') -Arguments @('-ManifestOnly', '-Prefix', $verifyPrefix, '-DryRun')
    Assert-VitteTest -Condition ($badVerifyResult.ExitCode -eq 1) -Message 'manifest verification rejects modified files'
    [IO.File]::WriteAllText($verifyFixture.FilePath, 'Vitte installer fixture', [Text.UTF8Encoding]::new($false))

    $dependencyResult = Invoke-VitteScriptProcess -ScriptPath (Join-Path $windowsInstaller 'dependencies.ps1') -Arguments @('-DryRun')
    Assert-VitteTest -Condition ($dependencyResult.ExitCode -eq 3) -Message 'dependency dry run detects tools without installing packages'

    $editorResult = Invoke-VitteScriptProcess -ScriptPath (Join-Path $windowsInstaller 'editors.ps1') -Arguments @('-Action', 'List', '-DryRun')
    Assert-VitteTest -Condition ($editorResult.ExitCode -eq 0) -Message 'editor integration inventory runs without installing or changing editors'

    $installPrefix = Join-Path $script:TemporaryRoot 'install fixture'
    $installResult = Invoke-VitteScriptProcess -ScriptPath (Join-Path $windowsInstaller 'install.ps1') -Arguments @('-Prefix', $installPrefix, '-DryRun')
    Assert-VitteTest -Condition ($installResult.ExitCode -eq 3) -Message 'native install exits with unsupported status before changing files'
    Assert-VitteTest -Condition (-not (Test-Path -LiteralPath $installPrefix)) -Message 'unsupported native install creates no prefix'

    $updateResult = Invoke-VitteScriptProcess -ScriptPath (Join-Path $windowsInstaller 'update.ps1') -Arguments @('-Prefix', $installPrefix, '-DryRun')
    Assert-VitteTest -Condition ($updateResult.ExitCode -eq 3) -Message 'update clearly reports unsupported native installation'
    $repairResult = Invoke-VitteScriptProcess -ScriptPath (Join-Path $windowsInstaller 'repair.ps1') -Arguments @('-Prefix', $installPrefix, '-DryRun')
    Assert-VitteTest -Condition ($repairResult.ExitCode -eq 3) -Message 'repair clearly reports unsupported native installation'

    $uninstallPrefix = Join-Path $script:TemporaryRoot 'uninstall fixture'
    $uninstallFixture = New-VitteFixtureManifest -Prefix $uninstallPrefix -EnvironmentScope ''
    $userEmptyDirectory = Join-Path $uninstallPrefix 'my empty project directory'
    New-Item -ItemType Directory -Path $userEmptyDirectory | Out-Null
    $uninstallDryRun = Invoke-VitteScriptProcess -ScriptPath (Join-Path $windowsInstaller 'uninstall.ps1') -Arguments @('-Prefix', $uninstallPrefix, '-DryRun')
    Assert-VitteTest -Condition ($uninstallDryRun.ExitCode -eq 0) -Message 'uninstall dry run validates its manifest'
    Assert-VitteTest -Condition (Test-Path -LiteralPath $uninstallFixture.FilePath -PathType Leaf) -Message 'uninstall dry run does not delete owned files'
    $uninstallResult = Invoke-VitteScriptProcess -ScriptPath (Join-Path $windowsInstaller 'uninstall.ps1') -Arguments @('-Prefix', $uninstallPrefix, '-Yes')
    Assert-VitteTest -Condition ($uninstallResult.ExitCode -eq 0) -Message 'uninstall removes manifest-owned files in a disposable prefix'
    Assert-VitteTest -Condition (-not (Test-Path -LiteralPath $uninstallFixture.FilePath)) -Message 'owned fixture file was removed'
    Assert-VitteTest -Condition (Test-Path -LiteralPath $userEmptyDirectory -PathType Container) -Message 'uninstall preserves unowned user directories, even when empty'
    Assert-VitteTest -Condition (Test-Path -LiteralPath $verifyFixture.FilePath -PathType Leaf) -Message 'uninstall preserves a separate Vitte prefix and user data'

    $modifiedPrefix = Join-Path $script:TemporaryRoot 'modified fixture'
    $modifiedFixture = New-VitteFixtureManifest -Prefix $modifiedPrefix -EnvironmentScope ''
    [IO.File]::WriteAllText($modifiedFixture.FilePath, 'user modification', [Text.UTF8Encoding]::new($false))
    $modifiedUninstall = Invoke-VitteScriptProcess -ScriptPath (Join-Path $windowsInstaller 'uninstall.ps1') -Arguments @('-Prefix', $modifiedPrefix, '-Yes')
    Assert-VitteTest -Condition ($modifiedUninstall.ExitCode -eq 0) -Message 'uninstall completes while preserving files whose checksums changed'
    Assert-VitteTest -Condition (Test-Path -LiteralPath $modifiedFixture.FilePath -PathType Leaf) -Message 'user-modified file is preserved'
    Assert-VitteTest -Condition (Test-Path -LiteralPath $modifiedFixture.ManifestPath -PathType Leaf) -Message 'manifest is retained when files need review'

    Write-Host ("Completed {0} Windows installer checks under PowerShell {1} ({2})." -f $script:Passed, $PSVersionTable.PSVersion, $PSVersionTable.PSEdition)
} finally {
    if (Test-Path -LiteralPath $script:TemporaryRoot -PathType Container) {
        Remove-Item -LiteralPath $script:TemporaryRoot -Recurse -Force
    }
}
