param([ValidateSet('Word', 'Excel', 'PowerPoint', 'all')][string]$OfficeHost = 'all')
$ErrorActionPreference = 'Stop'
Write-Host 'Automated smoke test: creates test documents and closes its Office instances when finished.'
Write-Host 'For interactive testing, use npm run start:word, start:excel, start:ppt or start:all.'
$nativeRoot = Split-Path -Parent $PSScriptRoot
$executable = Join-Path $nativeRoot 'build-ninja-x64/office-smoke.exe'
if (!(Test-Path -LiteralPath $executable)) { throw 'Build the x64 native tests first.' }
$output = Join-Path $nativeRoot ('artifacts/smoke/' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
$hosts = if ($OfficeHost -eq 'all') { @('Word', 'Excel', 'PowerPoint') } else { @($OfficeHost) }
$failures = @()
foreach ($hostName in $hosts) {
  & $executable $hostName $output
  if ($LASTEXITCODE -ne 0) { $failures += $hostName }
}
if ($failures.Count) { throw ('Office integration failed: ' + ($failures -join ', ')) }
Write-Output "Office test documents: $output"
