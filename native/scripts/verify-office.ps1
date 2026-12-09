param(
  [ValidateSet('Word', 'Excel', 'PowerPoint', 'all')][string]$OfficeHost = 'all',
  [ValidateSet('png', 'svg', 'all')][string]$Format = 'all'
)
$ErrorActionPreference = 'Stop'
Write-Host 'Automated smoke test: creates test documents and closes its Office instances when finished.'
Write-Host 'For interactive testing, use npm run start:word, start:excel, start:ppt or start:all.'
$nativeRoot = Split-Path -Parent $PSScriptRoot
$executable = Join-Path $nativeRoot 'build-ninja-x64/office-smoke.exe'
if (!(Test-Path -LiteralPath $executable)) { throw 'Build the x64 native tests first.' }
$output = Join-Path $nativeRoot ('artifacts/smoke/' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
$hosts = if ($OfficeHost -eq 'all') { @('Word', 'Excel', 'PowerPoint') } else { @($OfficeHost) }
$failures = @()
Add-Type -AssemblyName System.IO.Compression.FileSystem
foreach ($hostName in $hosts) {
  $processName = @{ Word = 'WINWORD'; Excel = 'EXCEL'; PowerPoint = 'POWERPNT' }[$hostName]
  $existingIds = @(Get-Process -Name $processName -ErrorAction SilentlyContinue | ForEach-Object Id)
  # Reuse one application instance for both formats: PowerPoint's COM server
  # can remain unavailable briefly after Quit even once its process exits.
  & $executable $hostName $output $Format
  $testFailed = $LASTEXITCODE -ne 0
  # Quit can return before Office finishes shutting down its COM server.
  $created = @(Get-Process -Name $processName -ErrorAction SilentlyContinue | Where-Object { $_.Id -notin $existingIds })
  if ($created.Count) { $created | Wait-Process -Timeout 15 -ErrorAction SilentlyContinue }
  if ($testFailed) { $failures += "$hostName/$Format"; continue }
  if ($Format -ne 'png') {
    $extension = @{ Word = 'docx'; Excel = 'xlsx'; PowerPoint = 'pptx' }[$hostName]
    $package = [System.IO.Compression.ZipFile]::OpenRead((Join-Path $output "$hostName-svg.$extension"))
    try {
      $vectors = @($package.Entries | Where-Object { $_.FullName -match '/media/[^/]+\.svg$' })
      if (!$vectors.Count) { throw "$hostName did not preserve the SVG vector image." }
      Write-Output "$hostName saved SVG vector media successfully."
    } finally { $package.Dispose() }
  }
}
if ($failures.Count) { throw ('Office integration failed: ' + ($failures -join ', ')) }
Write-Output "Office test documents: $output"
