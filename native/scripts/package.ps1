param(
  [string]$InnoCompiler,
  [string]$OfflineRuntime,
  [switch]$SkipBuild
)
$ErrorActionPreference = 'Stop'
$nativeRoot = Split-Path -Parent $PSScriptRoot
if (!$SkipBuild) { & (Join-Path $PSScriptRoot 'build.ps1') }
if (!$InnoCompiler) {
  $compilerCommand = Get-Command ISCC.exe -ErrorAction SilentlyContinue
  if ($compilerCommand) { $InnoCompiler = $compilerCommand.Source }
  else {
    $candidate = Join-Path ${env:ProgramFiles(x86)} 'Inno Setup 6/ISCC.exe'
    if (Test-Path -LiteralPath $candidate) { $InnoCompiler = $candidate }
  }
}
if (!$InnoCompiler -or !(Test-Path -LiteralPath $InnoCompiler)) {
  throw 'Install Inno Setup 6 or pass -InnoCompiler with the full ISCC.exe path.'
}
if ($OfflineRuntime) {
  $runtime = (Resolve-Path -LiteralPath $OfflineRuntime).Path
} else {
  $runtime = Join-Path $nativeRoot '.cache/downloads/MicrosoftEdgeWebview2Setup.exe'
  if (!(Test-Path -LiteralPath $runtime)) {
    & curl.exe -L --fail --retry 2 --max-time 180 'https://go.microsoft.com/fwlink/p/?LinkId=2124703' -o $runtime
    if ($LASTEXITCODE -ne 0) { throw 'Could not download the Microsoft WebView2 bootstrapper.' }
  }
}
$signature = Get-AuthenticodeSignature -LiteralPath $runtime
if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch 'O=Microsoft Corporation') {
  throw 'The WebView2 installer must have a valid Microsoft Authenticode signature.'
}
foreach ($arch in @('x86', 'x64')) {
  if (!(Test-Path -LiteralPath (Join-Path $nativeRoot "artifacts/$arch/MermaidOfficeAddin.dll"))) {
    throw "Missing $arch add-in. Run npm run build first."
  }
}
& $InnoCompiler "/DRuntimeInstaller=$runtime" (Join-Path $nativeRoot 'installer/MermaidOffice.iss')
if ($LASTEXITCODE -ne 0) { throw 'Installer compilation failed.' }
Write-Output ('Installer: ' + (Join-Path $nativeRoot 'artifacts/installer/MermaidOfficeSetup-0.1.0.exe'))
