param(
  [string]$InstallerPath
)
$ErrorActionPreference = 'Stop'
$nativeRoot = Split-Path -Parent $PSScriptRoot
if (!$InstallerPath) {
  $cmake = Get-Content -Raw -LiteralPath (Join-Path $nativeRoot 'CMakeLists.txt')
  if ($cmake -notmatch 'project\(\s*Graphloom\s+VERSION\s+([0-9]+(\.[0-9]+)+)') {
    throw 'Cannot read the product version from native/CMakeLists.txt.'
  }
  $version = $Matches[1]
  $InstallerPath = Join-Path $nativeRoot "artifacts/installer/GraphloomSetup-$version.exe"
} else {
  $InstallerPath = (Resolve-Path -LiteralPath $InstallerPath).Path
}
if (!(Test-Path -LiteralPath $InstallerPath -PathType Leaf)) {
  throw "Installer not found: $InstallerPath. Run package.ps1 first or pass -InstallerPath."
}
$installer = (Resolve-Path -LiteralPath $InstallerPath).Path
$running = Get-Process WINWORD,EXCEL,POWERPNT -ErrorAction SilentlyContinue
if ($running) { throw 'Save your documents and close Office before installing the local build.' }
$log = Join-Path $nativeRoot 'artifacts/installer/install.log'
$process = Start-Process -FilePath $installer -ArgumentList @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', "/LOG=`"$log`"") -WindowStyle Hidden -Wait -PassThru
if ($process.ExitCode -ne 0) { throw "Installer failed ($($process.ExitCode)). See $log" }
Write-Output ('Installed Graphloom for the current user. Log: ' + $log)
