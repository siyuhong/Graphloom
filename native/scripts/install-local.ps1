$ErrorActionPreference = 'Stop'
$nativeRoot = Split-Path -Parent $PSScriptRoot
$installer = Join-Path $nativeRoot 'artifacts/installer/MermaidOfficeSetup-0.1.0.exe'
if (!(Test-Path -LiteralPath $installer)) { throw 'Build the installer first.' }
$running = Get-Process WINWORD,EXCEL,POWERPNT -ErrorAction SilentlyContinue
if ($running) { throw 'Save your documents and close Office before installing the local build.' }
$log = Join-Path $nativeRoot 'artifacts/installer/install.log'
$process = Start-Process -FilePath $installer -ArgumentList @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', "/LOG=`"$log`"") -WindowStyle Hidden -Wait -PassThru
if ($process.ExitCode -ne 0) { throw "Installer failed ($($process.ExitCode)). See $log" }
Write-Output ('Installed Mermaid for Office for the current user. Log: ' + $log)
