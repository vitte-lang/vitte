[CmdletBinding()]
param(
    [Parameter(Position = 0)]
    [ValidateSet('build', 'run', 'check', 'version')]
    [string]$Command = 'version',

    [Parameter(Position = 1)]
    [string]$Source,

    [string]$Output
)

$ErrorActionPreference = 'Stop'

$Root = Split-Path -Parent $PSScriptRoot
$Bin = Join-Path $Root 'bin'
$Compiler = Join-Path $Bin 'vittec.exe'
$Runtime = Join-Path $Root 'lib\libvitte.a'

function Invoke-VitteNative {
    param(
        [Parameter(Mandatory = $true)][string]$Program,
        [Parameter(Mandatory = $true)][string[]]$Arguments
    )

    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "Native command failed with exit code ${LASTEXITCODE}: $Program"
    }
}

if ($Command -eq 'version') {
    Invoke-VitteNative -Program $Compiler -Arguments @('-v')
    exit 0
}

if (-not $Source) {
    throw "A Vitte source file is required for '$Command'."
}
if (-not (Test-Path -LiteralPath $Source -PathType Leaf)) {
    throw "Vitte source file not found: $Source"
}
$Source = (Resolve-Path -LiteralPath $Source).Path

if ($Command -eq 'check') {
    Invoke-VitteNative -Program $Compiler -Arguments @('--check', '-a', 'x86_64', $Source)
    exit 0
}

if (-not (Test-Path -LiteralPath $Runtime -PathType Leaf)) { throw "Vitte runtime archive not found: $Runtime" }

$GccCommand = Get-Command 'gcc.exe', 'gcc' -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $GccCommand) {
    throw 'An x86_64 MinGW-w64 GCC toolchain is required. Install GCC and ensure gcc.exe is on PATH.'
}
$Gcc = $GccCommand.Source
$GccTarget = & $Gcc '-dumpmachine'
if ($LASTEXITCODE -ne 0 -or $GccTarget -notmatch '^x86_64.*mingw') {
    throw "The GCC toolchain must target x86_64 Windows; detected '$GccTarget'."
}

if (-not $Output) {
    $Output = [IO.Path]::ChangeExtension($Source, '.exe')
}
$Output = [IO.Path]::GetFullPath($Output)
$OutputDirectory = Split-Path -Parent $Output
if (-not (Test-Path -LiteralPath $OutputDirectory -PathType Container)) {
    New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
}

$Work = Join-Path ([IO.Path]::GetTempPath()) ('vitte-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $Work | Out-Null
try {
    $Object = Join-Path $Work 'program.obj'
    Invoke-VitteNative -Program $Compiler -Arguments @('--target=x86_64-w64-windows-gnu', '--emit=obj', '--entry-wrapper', '-o', $Object, $Source)
    Invoke-VitteNative -Program $Gcc -Arguments @($Object, $Runtime, '-o', $Output, '-lm')
    Write-Host "Built: $Output"

    if ($Command -eq 'run') {
        Invoke-VitteNative -Program $Output -Arguments @()
    }
} finally {
    Remove-Item -LiteralPath $Work -Recurse -Force -ErrorAction SilentlyContinue
}
