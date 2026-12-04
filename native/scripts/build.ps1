param(
  [ValidateSet('x86', 'x64', 'all')][string]$Architecture = 'all',
  [switch]$SkipUi
)
$ErrorActionPreference = 'Stop'
$nativeRoot = Split-Path -Parent $PSScriptRoot
$repoRoot = Split-Path -Parent $nativeRoot
& (Join-Path $PSScriptRoot 'restore.ps1')
Push-Location $repoRoot
try {
  if (!$SkipUi) {
    & npm.cmd run build:ui
    if ($LASTEXITCODE -ne 0) { throw 'Native editor build failed.' }
  }
  $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
  if (!(Test-Path -LiteralPath $vswhere)) { throw 'Install Visual Studio 2022 C++ tools and ATL.' }
  $vsRoot = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.ATL -property installationPath
  if (!$vsRoot) { throw 'No Visual Studio installation with C++ ATL was found.' }
  $vcvars = Join-Path $vsRoot 'VC/Auxiliary/Build/vcvarsall.bat'
  $architectures = if ($Architecture -eq 'all') { @('x86', 'x64') } else { @($Architecture) }
  foreach ($arch in $architectures) {
    $buildDir = Join-Path $nativeRoot "build-ninja-$arch"
    $commandFile = Join-Path $nativeRoot ".cache/build-$arch.cmd"
    $vcArch = if ($arch -eq 'x86') { 'x64_x86' } else { 'x64' }
    # All interpolated values are trusted local paths; keep command metacharacters out.
    foreach ($value in @($vcvars, $buildDir, $nativeRoot)) {
      if ($value -match '[%"\r\n&|<>^]') { throw 'Unsupported metacharacter in the build path.' }
    }
    $commands = @(
      '@echo off',
      "call `"$vcvars`" $vcArch >nul",
      'if errorlevel 1 exit /b 1',
      'chcp 65001 >nul',
      "cmake -S `"$nativeRoot`" -B `"$buildDir`" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON",
      'if errorlevel 1 exit /b 1',
      "cmake --build `"$buildDir`" --parallel 4",
      'if errorlevel 1 exit /b 1',
      "ctest --test-dir `"$buildDir`" --output-on-failure",
      'exit /b %errorlevel%'
    )
    [System.IO.File]::WriteAllLines($commandFile, $commands, [System.Text.Encoding]::Default)
    & cmd.exe /d /c $commandFile
    if ($LASTEXITCODE -ne 0) { throw "Native $arch build or tests failed." }
  }
} finally { Pop-Location }
