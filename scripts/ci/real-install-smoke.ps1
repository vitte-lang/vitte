param(
  [string]$VitteBin = $(if ($env:VITTE_BIN) { $env:VITTE_BIN } else { "vitte" }),
  [string]$CCompiler = $(if ($env:CC) { $env:CC } else { "gcc" }),
  [string]$WorkDir = $env:WORKDIR
)

$ErrorActionPreference = "Stop"
$vitteCommand = Get-Command $VitteBin -ErrorAction Stop
$VitteBin = $vitteCommand.Source
$installRoot = Split-Path -Parent (Split-Path -Parent $VitteBin)
$integrationRoot = Join-Path $installRoot "share/vitte"
$VitteCommand = Join-Path (Split-Path -Parent $VitteBin) "vitte.cmd"
$BootstrapBin = Join-Path (Split-Path -Parent $VitteBin) "vitte-bootstrap.exe"
$BootstrapCommand = Join-Path (Split-Path -Parent $VitteBin) "vitte-bootstrap.cmd"
foreach ($required in @(
  (Join-Path $integrationRoot "VERSION"),
  (Join-Path $integrationRoot "INSTALLATION.json"),
  (Join-Path $integrationRoot "modules/core/package.toml"),
  (Join-Path $integrationRoot "modules/core/src/num/checked.vit"),
  (Join-Path $integrationRoot "modules/json/package.toml"),
  $VitteCommand,
  $BootstrapBin,
  $BootstrapCommand
)) {
  if (-not (Test-Path -LiteralPath $required -PathType Leaf)) {
    throw "Missing installed compiler or module file: $required"
  }
}
foreach ($relative in @(
  "editors/vim/syntax/vitte.vim",
  "editors/emacs/vitte-mode.el",
  "editors/nano/vitte.nanorc",
  "editors/geany/filetypes.vitte.conf",
  "completions/bash/vitte",
  "completions/fish/vitte.fish",
  "completions/zsh/_vitte"
)) {
  $integration = Join-Path $integrationRoot $relative
  if (-not (Test-Path -LiteralPath $integration -PathType Leaf) -or
      (Get-Item -LiteralPath $integration).Length -eq 0) {
    throw "Missing installed integration: $integration"
  }
}
$ccCommand = Get-Command $CCompiler -ErrorAction Stop
$CCompiler = $ccCommand.Source
$temporaryWorkDir = [string]::IsNullOrWhiteSpace($WorkDir)
if ($temporaryWorkDir) {
  $WorkDir = Join-Path ([System.IO.Path]::GetTempPath()) ("vitte-real-install-smoke-" + [guid]::NewGuid().ToString("N"))
}
New-Item -ItemType Directory -Force -Path $WorkDir | Out-Null

function Invoke-Vitte {
  param([string[]]$CommandArgs)
  & $VitteCommand @CommandArgs
  if ($LASTEXITCODE -ne 0) {
    throw ("Vitte command failed with exit code {0}: {1}" -f $LASTEXITCODE, ($CommandArgs -join ' '))
  }
}

function Invoke-Bootstrap {
  param([string[]]$CommandArgs)
  & $BootstrapCommand @CommandArgs
  if ($LASTEXITCODE -ne 0) {
    throw ("Vitte bootstrap command failed with exit code {0}: {1}" -f $LASTEXITCODE, ($CommandArgs -join ' '))
  }
}

$source = @"
proc main() -> int {
  return 0;
}
"@
$smoke = Join-Path $WorkDir "smoke.vit"
Set-Content -Path $smoke -Value $source -Encoding ASCII
$moduleSource = @"
space installed_core_smoke;
use core::num::checked::{checked_i64_add};

proc main() -> int {
  let result = checked_i64_add(20, 22);
  if not result.success { return 1; }
  if result.value != 42 { return 2; }
  return 0;
}
"@
$moduleSmoke = Join-Path $WorkDir "installed-core-smoke.vit"
Set-Content -Path $moduleSmoke -Value $moduleSource -Encoding ASCII

$expectedVersion = (Get-Content -LiteralPath (Join-Path $integrationRoot "VERSION") -Raw).Trim()
$nativeVersion = @(& $VitteBin "--version")
if ($LASTEXITCODE -ne 0) { throw "Installed native compiler could not report its version." }
if ($nativeVersion[0] -ne "vitte $expectedVersion" -or
    $nativeVersion -notcontains "frontend: Vitte command dispatcher") {
  throw "Installed native compiler version or frontend identity is incorrect: $($nativeVersion -join '; ')"
}
$bootstrapVersion = @(& $BootstrapBin "--version")
if ($LASTEXITCODE -ne 0) { throw "Installed C17 bootstrap seed could not report its version." }
if ($bootstrapVersion[0] -ne "vitte $expectedVersion" -or
    $bootstrapVersion -notcontains "frontend: C17 bootstrap") {
  throw "Installed bootstrap seed version or frontend identity is incorrect: $($bootstrapVersion -join '; ')"
}

Push-Location $WorkDir
try {
  # Required post-install contract:
  $doctor = Join-Path (Split-Path -Parent $VitteBin) "vitte-installer-doctor.cmd"
  if (Test-Path $doctor) {
    & $doctor
    if ($LASTEXITCODE -ne 0) { throw "Installer doctor failed with exit code $LASTEXITCODE" }
  }
  Remove-Item Env:VITTE_MODULE_PATH -ErrorAction SilentlyContinue
  Remove-Item Env:VITTE_ROOT -ErrorAction SilentlyContinue
  Invoke-Vitte -CommandArgs @("--version")
  Invoke-Vitte -CommandArgs @("--help")
  Invoke-Vitte -CommandArgs @("check", "smoke.vit")
  # Windows host-tool invocation is not available in the compiler shim yet.
  # Exercise the installed compiler through C emission and the runner's GCC.
  Invoke-Vitte -CommandArgs @("compile", "smoke.vit", "--emit-c", "-o", "smoke.c")
  & $CCompiler -std=c17 smoke.c -o smoke.exe
  if ($LASTEXITCODE -ne 0) {
    throw "C compiler failed with exit code $LASTEXITCODE"
  }
  $smokeProgram = ".\smoke.exe"
  if (-not (Test-Path $smokeProgram)) { throw "Vitte smoke executable was not produced in $WorkDir" }
  & $smokeProgram
  if ($LASTEXITCODE -ne 0) { throw "Vitte smoke program failed with exit code $LASTEXITCODE" }

  Invoke-Bootstrap -CommandArgs @("check", "installed-core-smoke.vit")
  Invoke-Bootstrap -CommandArgs @("compile", "installed-core-smoke.vit", "--emit-c", "-o", "installed-core-smoke.c")
  & $CCompiler -std=c17 installed-core-smoke.c -o installed-core-smoke.exe
  if ($LASTEXITCODE -ne 0) { throw "C compiler failed on the installed core-module smoke with exit code $LASTEXITCODE" }
  & ".\installed-core-smoke.exe"
  if ($LASTEXITCODE -ne 0) { throw "Installed core-module smoke failed with exit code $LASTEXITCODE" }
  Write-Host "[real-install-smoke] OK bin=$VitteBin workdir=$WorkDir"
} finally {
  Pop-Location
  if ($temporaryWorkDir) {
    Remove-Item -LiteralPath $WorkDir -Recurse -Force
  }
}
