param(
    [Parameter(Position=0)]
    [ValidateSet("build", "run", "check", "version")]
    [string]$Command = "version",

    [Parameter(Position=1)]
    [string]$Source,

    [string]$Output
)

$ErrorActionPreference = "Stop"

$Root = Split-Path $PSScriptRoot -Parent
$Compiler = Join-Path $PSScriptRoot "vittec.exe"
$QBE = Join-Path $PSScriptRoot "qbe.exe"
$Runtime = Join-Path $Root "lib\libvitte.a"

function Invoke-Native {
    param(
        [string]$Program,
        [string[]]$Arguments
    )

    & $Program @Arguments

    if ($LASTEXITCODE -ne 0) {
        throw "$Program failed: $LASTEXITCODE"
    }
}

if ($Command -eq "version") {
    Invoke-Native $Compiler @("-v")
    exit 0
}

if (-not $Source) {
    throw "Source file required."
}

$Source = (Resolve-Path -LiteralPath $Source).Path

if ($Command -eq "check") {
    Invoke-Native $Compiler @("--check", "-a", "x86_64", $Source)
    exit 0
}

if (-not $Output) {
    $Output = [IO.Path]::ChangeExtension($Source, ".exe")
}

$Output = [IO.Path]::GetFullPath($Output)
$GCC = (Get-Command gcc.exe -ErrorAction Stop).Source

$Work = Join-Path ([IO.Path]::GetTempPath()) (
    "vitte-" + [Guid]::NewGuid().ToString()
)

New-Item -ItemType Directory -Path $Work | Out-Null

try {
    $IR = Join-Path $Work "program.ssa"
    $Assembly = Join-Path $Work "program.s"

    Invoke-Native $Compiler @(
        "-a", "x86_64", "-o", $IR, $Source
    )

    Invoke-Native $QBE @(
        "-t", "amd64_win", "-o", $Assembly, $IR
    )

    Invoke-Native $GCC @(
        $Assembly, $Runtime, "-o", $Output, "-lm"
    )

    Write-Host "Built: $Output"

    if ($Command -eq "run") {
        Invoke-Native $Output @()
    }
}
finally {
    Remove-Item -LiteralPath $Work -Recurse -Force
}
