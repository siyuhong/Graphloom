param(
  [string]$InnoCompiler,
  [string]$OfflineRuntime,
  [string]$OfflineRuntimeX86,
  [string]$OfflineRuntimeX64,
  [switch]$SkipBuild
)
$ErrorActionPreference = 'Stop'
# npm launched from PowerShell 7 inherits its module paths, which hides
# Get-AuthenticodeSignature from Windows PowerShell 5.1. Prefer the running
# engine's modules.
$env:PSModulePath = [System.IO.Path]::Combine($PSHOME, 'Modules') + ';' + $env:PSModulePath
$nativeRoot = Split-Path -Parent $PSScriptRoot

function Resolve-InnoCompiler([string]$Path) {
  $resolved = Resolve-Path -LiteralPath $Path -ErrorAction SilentlyContinue
  if (!$resolved) { return $null }
  $fullPath = $resolved.Path
  if (Test-Path -LiteralPath $fullPath -PathType Container) {
    return (Join-Path $fullPath 'ISCC.exe')
  }
  return $fullPath
}

function Get-ProductVersion {
  $project = Get-Content -Raw -LiteralPath (Join-Path $nativeRoot 'CMakeLists.txt')
  if ($project -notmatch 'project\(\s*Graphloom\s+VERSION\s+([0-9]+(\.[0-9]+)+)') {
    throw 'Cannot read the product version from native/CMakeLists.txt.'
  }
  return $Matches[1]
}

function Test-MicrosoftSignature([string]$Path) {
  $signature = Get-AuthenticodeSignature -LiteralPath $Path
  return ($signature.Status -eq 'Valid' -and
    $signature.SignerCertificate.Subject -match 'O=Microsoft Corporation')
}

function Resolve-RuntimeInstaller([string]$Path, [string]$Label) {
  $resolved = (Resolve-Path -LiteralPath $Path).Path
  if (!(Test-MicrosoftSignature $resolved)) {
    throw "$Label must be a Microsoft-signed WebView2 installer: $resolved"
  }
  return $resolved
}

function Get-WebView2Bootstrapper {
  $downloads = Join-Path $nativeRoot '.cache/downloads'
  New-Item -ItemType Directory -Force -Path $downloads | Out-Null
  $bootstrapper = Join-Path $downloads 'MicrosoftEdgeWebview2Setup.exe'
  # Retry once so a truncated download does not poison the cache forever.
  foreach ($attempt in 1..2) {
    if (!(Test-Path -LiteralPath $bootstrapper)) {
      & curl.exe -L --fail --retry 2 --max-time 180 'https://go.microsoft.com/fwlink/p/?LinkId=2124703' -o $bootstrapper
      if ($LASTEXITCODE -ne 0) {
        Remove-Item -LiteralPath $bootstrapper -Force -ErrorAction SilentlyContinue
        throw 'Could not download the Microsoft WebView2 bootstrapper.'
      }
    }
    if (Test-MicrosoftSignature $bootstrapper) { return $bootstrapper }
    Remove-Item -LiteralPath $bootstrapper -Force -ErrorAction SilentlyContinue
  }
  throw 'The WebView2 bootstrapper is not validly signed by Microsoft.'
}

$version = Get-ProductVersion
if (!$SkipBuild) { & (Join-Path $PSScriptRoot 'build.ps1') }
if (!$InnoCompiler) {
  throw 'Pass -InnoCompiler with the Inno Setup folder that contains ISCC.exe, for example: npm run package -- -InnoCompiler "C:\Program Files (x86)\Inno Setup 6"'
}
$requestedCompiler = $InnoCompiler
$InnoCompiler = Resolve-InnoCompiler $requestedCompiler
if (!$InnoCompiler -or !(Test-Path -LiteralPath $InnoCompiler -PathType Leaf)) {
  throw "ISCC.exe was not found in: $requestedCompiler"
}
$defines = @("/DProductVersion=$version")
if ($OfflineRuntime -and ($OfflineRuntimeX86 -or $OfflineRuntimeX64)) {
  throw 'Pass either -OfflineRuntime or -OfflineRuntimeX86/-OfflineRuntimeX64, not both.'
}
if ($OfflineRuntimeX86 -or $OfflineRuntimeX64) {
  if ($OfflineRuntimeX86) {
    $defines += '/DRuntimeInstallerX86=' + (Resolve-RuntimeInstaller $OfflineRuntimeX86 'The x86 WebView2 runtime installer')
  }
  if ($OfflineRuntimeX64) {
    $defines += '/DRuntimeInstallerX64=' + (Resolve-RuntimeInstaller $OfflineRuntimeX64 'The x64 WebView2 runtime installer')
  }
} else {
  $runtime = if ($OfflineRuntime) {
    Resolve-RuntimeInstaller $OfflineRuntime 'The WebView2 runtime installer'
  } else {
    Get-WebView2Bootstrapper
  }
  $defines += '/DRuntimeInstaller=' + $runtime
}
foreach ($arch in @('x86', 'x64')) {
  foreach ($file in @('MermaidOfficeAddin.dll', 'MermaidRuntimeProbe.exe')) {
    $path = Join-Path $nativeRoot "artifacts/$arch/$file"
    if (!(Test-Path -LiteralPath $path)) { throw "Missing $path. Run npm run build first." }
  }
}
& $InnoCompiler @defines (Join-Path $nativeRoot 'installer/Graphloom.iss')
if ($LASTEXITCODE -ne 0) { throw 'Installer compilation failed.' }
$setup = Join-Path $nativeRoot "artifacts/installer/GraphloomSetup-$version.exe"
if (!(Test-Path -LiteralPath $setup)) { throw "Installer was not created: $setup" }
Write-Output ('Installer: ' + $setup)
