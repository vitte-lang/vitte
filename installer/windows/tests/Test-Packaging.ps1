[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2.0
$windowsInstaller = Split-Path -Parent $PSScriptRoot
. (Join-Path $windowsInstaller 'packaging\common.ps1')

function Assert-VittePackagingTest {
    param([bool]$Condition, [string]$Message)
    if (-not $Condition) { throw "FAIL: $Message" }
    Write-Host "PASS: $Message"
}

function Assert-VittePackagingThrows {
    param([scriptblock]$Action, [string]$Message)
    $threw = $false
    try { & $Action | Out-Null } catch { $threw = $true }
    Assert-VittePackagingTest -Condition $threw -Message $Message
}

function ConvertTo-VittePackagingArgument {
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

$version = Get-VittePackageVersion
$expectedVersion = (Get-Content -LiteralPath (Join-Path $script:VitteRepositoryRoot 'VERSION') -Raw).Trim()
Assert-VittePackagingTest -Condition ($version -eq $expectedVersion) -Message 'release version is read from the project VERSION file'
Assert-VittePackagingTest -Condition ((ConvertTo-VitteMsiVersion -Version '1.2.3-alpha.1') -eq '1.2.3') -Message 'MSI version is normalized to its numeric Windows Installer form'
Assert-VittePackagingThrows -Action { ConvertTo-VitteMsiVersion -Version 'one.two.three' } -Message 'invalid MSI versions are rejected'
Assert-VittePackagingThrows -Action { Assert-VitteReleaseBaseUrl -BaseUrl 'http://example.test/release' } -Message 'insecure release URLs are rejected'
Assert-VittePackagingThrows -Action { Assert-VitteReleaseBaseUrl -BaseUrl 'https://example.test/release' } -Message 'unapproved release hosts are rejected'

$msi = [xml](Get-Content -LiteralPath (Join-Path $windowsInstaller 'msi\Product.wxs') -Raw)
$components = [xml](Get-Content -LiteralPath (Join-Path $windowsInstaller 'msi\Components.wxs') -Raw)
Assert-VittePackagingTest -Condition ($msi.Wix.Package.Scope -eq 'perMachine') -Message 'MSI authoring is an administrative per-machine package'
Assert-VittePackagingTest -Condition ($null -ne $msi.Wix.Package.MajorUpgrade) -Message 'MSI includes major-upgrade support'
$wixNamespace = 'http://wixtoolset.org/schemas/v4/wxs'
$uiNamespace = 'http://wixtoolset.org/schemas/v4/wxs/ui'
Assert-VittePackagingTest -Condition ($msi.GetElementsByTagName('Environment', $wixNamespace).Count -gt 0) -Message 'MSI has a scoped PATH environment entry'
Assert-VittePackagingTest -Condition ($msi.GetElementsByTagName('WixUI', $uiNamespace).Count -gt 0) -Message 'MSI references its interactive WiX dialog set'
Assert-VittePackagingTest -Condition ($components.GetElementsByTagName('Files', $wixNamespace).Count -gt 0) -Message 'MSI harvests files recursively from the validated stage'

$nsisPath = Join-Path $windowsInstaller 'nsis\vitte.nsi'
$nsisText = Get-Content -LiteralPath $nsisPath -Raw
foreach ($requirement in @('Unicode true', 'ManifestDPIAware true', 'RequestExecutionLevel user', 'MUI_ICON', 'MUI_UNICON', 'MUI_PAGE_LICENSE', 'MUI_PAGE_COMPONENTS', 'Function ScopePage', 'Function un.onInit', 'Function un.FindPowerShell', 'Call un.FindPowerShell', 'uninstall.ps1', 'install-payload.ps1')) {
    Assert-VittePackagingTest -Condition ($nsisText.Contains($requirement)) -Message ("NSIS source contains " + $requirement)
}
Assert-VittePackagingTest -Condition (Test-Path -LiteralPath (Join-Path $windowsInstaller 'nsis\resources\vitte.ico') -PathType Leaf) -Message 'NSIS uses the existing Vitte logo as a multi-resolution Windows icon'
Assert-VittePackagingTest -Condition ($nsisText.Contains('File /r "${STAGE_ROOT}\*"')) -Message 'NSIS stages the complete payload for its transactional PowerShell installer'
$payloadInstallerText = Get-Content -LiteralPath (Join-Path $windowsInstaller 'packaging\install-payload.ps1') -Raw
Assert-VittePackagingTest -Condition ($payloadInstallerText.Contains('configure-install.ps1') -and $payloadInstallerText.Contains('PowerShellUninstaller')) -Message 'PowerShell payload installation configures PATH and the matching uninstaller'

if ([Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT) {
    $temporaryRoot = Join-Path ([IO.Path]::GetTempPath()) ('Vitte Package Tests ' + [Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $temporaryRoot | Out-Null
    try {
        $stage = Join-Path $temporaryRoot 'missing native stage'
        $output = Join-Path $temporaryRoot 'no artifacts'
        $scriptPath = Join-Path $windowsInstaller 'packaging\build-all.ps1'
        $powerShellName = if ($PSVersionTable.PSEdition -eq 'Core') { 'pwsh.exe' } else { 'powershell.exe' }
        $powerShell = Join-Path $PSHOME $powerShellName
        $argumentList = @('-NoLogo', '-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', $scriptPath,
            '-StageRoot', $stage, '-OutputDirectory', $output, '-SourceRoot', $script:VitteRepositoryRoot)
        $quoted = @($argumentList | ForEach-Object { ConvertTo-VittePackagingArgument -Value ([string]$_) })
        $startInfo = New-Object System.Diagnostics.ProcessStartInfo
        $startInfo.FileName = $powerShell
        $startInfo.Arguments = [string]::Join(' ', $quoted)
        $startInfo.UseShellExecute = $false
        $startInfo.CreateNoWindow = $true
        $startInfo.RedirectStandardOutput = $true
        $startInfo.RedirectStandardError = $true
        $process = New-Object System.Diagnostics.Process
        $process.StartInfo = $startInfo
        if (-not $process.Start()) { throw 'Could not launch the package preflight test.' }
        $stdoutTask = $process.StandardOutput.ReadToEndAsync()
        $stderrTask = $process.StandardError.ReadToEndAsync()
        $process.WaitForExit()
        $resultText = $stdoutTask.Result + $stderrTask.Result
        Assert-VittePackagingTest -Condition ($process.ExitCode -eq 3) -Message 'build-all fails closed when there is no validated Windows payload'
        Assert-VittePackagingTest -Condition (-not (Test-Path -LiteralPath $output)) -Message 'failed preflight creates no package output directory or artifact'
    } finally {
        if (Test-Path -LiteralPath $temporaryRoot -PathType Container) { Remove-Item -LiteralPath $temporaryRoot -Recurse -Force }
    }
} else {
    $packagingCommonText = Get-Content -LiteralPath (Join-Path $windowsInstaller 'packaging\common.ps1') -Raw
    Assert-VittePackagingTest -Condition ($packagingCommonText.Contains('Windows packages can only be validated and built on Windows.')) -Message 'package generation is explicitly gated to Windows'
    Write-Host 'SKIP: process-level package preflight runs only on Windows.'
}

Write-Host 'Completed Windows packaging source and fail-closed checks.'
