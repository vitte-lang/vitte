[CmdletBinding()]
param(
    [switch]$Help, [switch]$Version, [string]$Prefix,
    [switch]$User, [switch]$System, [switch]$Yes, [switch]$Silent,
    [switch]$DryRun, [switch]$Complete, [string]$LogPath
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'common.ps1')

if ($Help) { Write-Output 'Usage: uninstall.ps1 [-User|-System] [-Prefix DIR] [-Yes] [-Silent] [-DryRun] [-Complete] [-LogPath FILE]'; exit 0 }
if ($Version) { Write-Output ('vitte-installer ' + (Get-VitteVersion)); exit 0 }
if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) { [Console]::Error.WriteLine('The Vitte Windows uninstaller must run on Windows.'); exit 2 }

function Remove-VitteEmptyDirectories {
    param([string]$PrefixPath, [string[]]$OwnedDirectories)
    if (-not (Test-Path -LiteralPath $PrefixPath -PathType Container)) { return }
    foreach ($relative in $OwnedDirectories) {
        $directory = Resolve-VitteManifestFile -Prefix $PrefixPath -RelativePath ([string]$relative)
        try {
            $null = Assert-VitteNoReparsePath -Path $directory
            if (-not (Test-Path -LiteralPath $directory -PathType Container)) { continue }
            if ([IO.Directory]::GetFileSystemEntries($directory).Length -eq 0) {
                Remove-Item -LiteralPath $directory -Force -ErrorAction SilentlyContinue
            } else {
                Write-VitteLog -Level WARN -Message "Preserving non-empty Vitte directory: $relative"
            }
        } catch { Write-VitteLog -Level WARN -Message "Preserving unsafe or inaccessible directory: $relative" }
    }
}

function Remove-VitteManagedPath {
    param([string]$PrefixPath, $Environment, [switch]$DryRun)
    if (-not $Environment) { return $true }
    $scopeProperty = $Environment.PSObject.Properties['path_scope']
    $entryProperty = $Environment.PSObject.Properties['path_entry']
    if (-not $scopeProperty -or -not $entryProperty -or -not $Environment.path_scope -or -not $Environment.path_entry) { return $true }
    $scope = [string]$Environment.path_scope
    if ($scope -notin @('User', 'Machine')) {
        Write-VitteLog -Level WARN -Message "Unknown PATH scope '$scope'; preserving PATH."
        return $false
    }
    $expected = Join-Path $PrefixPath 'bin'
    $savedEntry = [string]$Environment.path_entry
    try { $matches = [string]::Equals([IO.Path]::GetFullPath($savedEntry).TrimEnd('\'), [IO.Path]::GetFullPath($expected).TrimEnd('\'), [StringComparison]::OrdinalIgnoreCase) }
    catch { $matches = $false }
    if (-not $matches) {
        Write-VitteLog -Level WARN -Message 'The manifest PATH entry does not match this prefix bin directory; preserving PATH.'
        return $false
    }
    if ($scope -eq 'Machine' -and -not (Test-VitteAdministrator)) {
        Write-VitteLog -Level WARN -Message 'Machine PATH removal needs administrator rights; preserving the PATH entry and manifest.'
        return $false
    }
    $target = if ($scope -eq 'Machine') { [EnvironmentVariableTarget]::Machine } else { [EnvironmentVariableTarget]::User }
    $currentPath = [Environment]::GetEnvironmentVariable('Path', $target)
    $updatedPath = Remove-VittePathValue -PathValue $currentPath -ExpectedEntry $expected
    if ($currentPath -eq $updatedPath) {
        Write-VitteLog -Message 'No matching Vitte PATH entry was present.'
        return $true
    }
    if ($DryRun) {
        Write-VitteLog -Message ("would remove the Vitte bin entry from {0} PATH" -f $scope)
        return $true
    }
    [Environment]::SetEnvironmentVariable('Path', $updatedPath, $target)
    Write-VitteLog -Message ("removed the Vitte bin entry from {0} PATH; open a new terminal to refresh it" -f $scope)
    return $true
}

function Remove-VitteUninstallRegistryEntry {
    param([string]$PrefixPath, $Manifest, [switch]$DryRun)
    $registryScopeProperty = $Manifest.PSObject.Properties['registry_scope']
    $scopeProperty = $Manifest.PSObject.Properties['scope']
    $scope = if ($registryScopeProperty) { [string]$Manifest.registry_scope } else { '' }
    if (-not $scope -and $scopeProperty) { $scope = [string]$Manifest.scope }
    if ($scope -notin @('user', 'system', 'User', 'Machine')) { return $true }
    if ($scope -in @('system', 'Machine') -and -not (Test-VitteAdministrator)) {
        Write-VitteLog -Level WARN -Message 'The Vitte uninstall registry key is system-wide and requires administrator rights; preserving it.'
        return $false
    }
    $providerRoot = if ($scope -in @('system', 'Machine')) { 'HKLM:' } else { 'HKCU:' }
    $keyPath = Join-Path $providerRoot $script:VitteUninstallKey
    if (-not (Test-Path -LiteralPath $keyPath)) { return $true }
    $entry = Get-ItemProperty -LiteralPath $keyPath -ErrorAction SilentlyContinue
    if (-not $entry -or $entry.DisplayName -notlike 'Vitte*' -or -not $entry.InstallLocation) {
        Write-VitteLog -Level WARN -Message 'The uninstall registry key is not clearly owned by this Vitte prefix; preserving it.'
        return $false
    }
    try { $locationMatches = [string]::Equals([IO.Path]::GetFullPath([string]$entry.InstallLocation).TrimEnd('\'), [IO.Path]::GetFullPath($PrefixPath).TrimEnd('\'), [StringComparison]::OrdinalIgnoreCase) }
    catch { $locationMatches = $false }
    if (-not $locationMatches) {
        Write-VitteLog -Level WARN -Message 'The uninstall registry key points to another installation; preserving it.'
        return $false
    }
    if ($DryRun) { Write-VitteLog -Message ("would remove Vitte uninstall registry key {0}" -f $keyPath); return $true }
    Remove-Item -LiteralPath $keyPath -Recurse -Force
    Write-VitteLog -Message 'removed the manifest-matched Vitte uninstall registry entry'
    return $true
}

try {
    if ($User -and $System) { throw 'Choose only one of -User or -System.' }
    if ($Silent -and -not $Yes -and -not $DryRun) { throw 'Silent uninstall requires -Yes so the removal is explicitly authorized.' }
    $effectiveUser = $User -or (-not $System -and -not $Prefix)
    $prefixPath = Get-VitteDefaultPrefix -User:$effectiveUser -System:$System -Prefix $Prefix
    $log = Start-VitteLog -Path $LogPath -DryRun:$DryRun
    if ($log) { Write-VitteLog -Message ("log file: {0}" -f $log) }
    $manifest = Get-VitteManifest -Prefix $prefixPath

    if ($Complete -and -not $Yes -and -not $Silent -and -not $DryRun) {
        $answer = Read-Host 'Also remove Vitte user configuration and state directories for the current account? [y/N]'
        if ($answer -notin @('y', 'Y', 'yes', 'YES')) { Write-VitteLog -Message 'Complete removal cancelled; continuing with installed files only.'; $Complete = $false }
    }

    if (-not $manifest) {
        Write-VitteLog -Message ("No Vitte manifest at {0}; installed files are already absent." -f (Join-Path $prefixPath 'share\vitte\install-manifest.json'))
    } else {
        $programFiles = [Environment]::GetFolderPath([Environment+SpecialFolder]::ProgramFiles)
        $scopeProperty = $manifest.PSObject.Properties['scope']
        $manifestScope = if ($scopeProperty) { [string]$manifest.scope } else { '' }
        $systemInstall = $System -or ($manifestScope -in @('system', 'Machine'))
        if ($programFiles) {
            $programFilesRoot = [IO.Path]::GetFullPath($programFiles).TrimEnd('\') + '\'
            if ($prefixPath.StartsWith($programFilesRoot, [StringComparison]::OrdinalIgnoreCase)) { $systemInstall = $true }
        }
        if ($systemInstall -and -not (Test-VitteAdministrator) -and -not $DryRun) {
            throw 'This is a system installation. Re-run the uninstaller from an elevated PowerShell session.'
        }
        if (-not $Yes -and -not $Silent -and -not $DryRun) {
            $answer = Read-Host "Remove unmodified manifest-owned Vitte files under $prefixPath? [y/N]"
            if ($answer -notin @('y', 'Y', 'yes', 'YES')) { Write-VitteLog -Message 'Uninstall cancelled.'; exit 1 }
        }

        $modified = $false
        foreach ($entry in $manifest.files) {
            $target = Resolve-VitteManifestFile -Prefix $prefixPath -RelativePath ([string]$entry.path)
            if (-not (Test-Path -LiteralPath $target)) { continue }
            try { $null = Assert-VitteNoReparsePath -Path $target }
            catch { Write-VitteLog -Level WARN -Message "Preserving linked path: $($entry.path)"; $modified = $true; continue }
            if (-not (Test-Path -LiteralPath $target -PathType Leaf)) {
                Write-VitteLog -Level WARN -Message "Preserving non-file path: $($entry.path)"
                $modified = $true
                continue
            }
            $actual = (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash
            if ($actual -ine $entry.sha256) {
                Write-VitteLog -Level WARN -Message "Preserving modified file: $($entry.path)"
                $modified = $true
                continue
            }
            if ($DryRun) { Write-VitteLog -Message ("would remove unchanged file: {0}" -f $entry.path) }
            else { Remove-Item -LiteralPath $target -Force }
        }

        $environmentProperty = $manifest.PSObject.Properties['environment']
        $environment = if ($environmentProperty) { $manifest.environment } else { $null }
        $pathRemoved = Remove-VitteManagedPath -PrefixPath $prefixPath -Environment $environment -DryRun:$DryRun
        $registryRemoved = Remove-VitteUninstallRegistryEntry -PrefixPath $prefixPath -Manifest $manifest -DryRun:$DryRun
        if (-not $pathRemoved -or -not $registryRemoved) { $modified = $true }
        if ($DryRun) {
            Write-VitteLog -Message 'Dry run complete; no files, PATH entries or registry values were changed.'
            if ($Complete) {
                foreach ($base in @($env:APPDATA, $env:LOCALAPPDATA)) {
                    if (-not $base) { continue }
                    $stateDirectory = Join-Path $base 'Vitte'
                    if (-not (Test-Path -LiteralPath $stateDirectory -PathType Container)) { continue }
                    if ([IO.Directory]::GetFileSystemEntries($stateDirectory).Length -eq 0) {
                        Write-VitteLog -Message ("would remove empty current-user state directory: {0}" -f $stateDirectory)
                    } else {
                        Write-VitteLog -Level WARN -Message ("would preserve non-empty user data directory: {0}" -f $stateDirectory)
                    }
                }
            }
            exit 0
        }
        $manifestPath = Join-Path $prefixPath 'share\vitte\install-manifest.json'
        if (-not $modified -and (Test-Path -LiteralPath $manifestPath -PathType Leaf)) {
            Remove-Item -LiteralPath $manifestPath -Force
        } elseif ($modified) {
            Write-VitteLog -Level WARN -Message ("Manifest retained for files or settings needing review: {0}" -f $manifestPath)
        }
        $ownedDirectories = @()
        $directoryProperty = $manifest.PSObject.Properties['installed_directories']
        if ($directoryProperty) { $ownedDirectories = @($manifest.installed_directories | Sort-Object { ([string]$_).Length } -Descending) }
        Remove-VitteEmptyDirectories -PrefixPath $prefixPath -OwnedDirectories $ownedDirectories
        Write-VitteLog -Message 'Removed unchanged manifest-owned Vitte files. Shared compiler, QBE and package-manager dependencies were left installed.'
    }

    if ($Complete) {
        $stateDirectories = New-Object 'System.Collections.Generic.List[string]'
        if ($env:APPDATA) { $stateDirectories.Add((Join-Path $env:APPDATA 'Vitte')) }
        if ($env:LOCALAPPDATA) { $stateDirectories.Add((Join-Path $env:LOCALAPPDATA 'Vitte')) }
        foreach ($directory in $stateDirectories.ToArray()) {
            if ([string]::IsNullOrWhiteSpace($directory) -or -not (Test-Path -LiteralPath $directory -PathType Container)) { continue }
            $null = Assert-VitteNoReparsePath -Path $directory
            if ([IO.Directory]::GetFileSystemEntries($directory).Length -ne 0) {
                Write-VitteLog -Level WARN -Message ("preserving non-empty user data directory: {0}" -f $directory)
                continue
            }
            if ($DryRun) { Write-VitteLog -Message ("would remove empty current-user state directory: {0}" -f $directory) }
            else {
                Remove-Item -LiteralPath $directory -Force
                Write-VitteLog -Message ("removed empty current-user state directory: {0}" -f $directory)
            }
        }
    }
    exit 0
} catch {
    Write-VitteLog -Level ERROR -Message $_.Exception.Message
    exit 1
}
