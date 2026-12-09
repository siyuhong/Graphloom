$ErrorActionPreference = 'Stop'
# npm launched from PowerShell 7 inherits its module paths, which hides
# Get-FileHash from Windows PowerShell 5.1. Prefer the running engine's modules.
$env:PSModulePath = [System.IO.Path]::Combine($PSHOME, 'Modules') + ';' + $env:PSModulePath
$nativeRoot = Split-Path -Parent $PSScriptRoot
$cacheRoot = Join-Path $nativeRoot '.cache'
$downloads = Join-Path $cacheRoot 'downloads'
New-Item -ItemType Directory -Force $downloads | Out-Null

function Get-PinnedFile([string]$Url, [string]$Destination, [string]$Sha256) {
  if (!(Test-Path -LiteralPath $Destination)) {
    & curl.exe -L --fail --retry 2 --max-time 180 $Url -o $Destination
    if ($LASTEXITCODE -ne 0) { throw "Download failed: $Url" }
  }
  if ((Get-FileHash -LiteralPath $Destination -Algorithm SHA256).Hash -ne $Sha256) {
    throw "Checksum mismatch: $Destination. Remove this cached download and retry."
  }
}

$webviewArchive = Join-Path $downloads 'webview2.nupkg'
Get-PinnedFile 'https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/1.0.3537.50/microsoft.web.webview2.1.0.3537.50.nupkg' $webviewArchive '5EA526BBD728ADDA0DA4D31219267E96460494A427E4894C4E09D9F320F4B9AA'
$webviewFolder = Join-Path $cacheRoot 'webview2'
if (!(Test-Path -LiteralPath (Join-Path $webviewFolder 'build/native/include/WebView2.h'))) {
  Add-Type -AssemblyName System.IO.Compression.FileSystem
  [System.IO.Compression.ZipFile]::ExtractToDirectory($webviewArchive, $webviewFolder)
}
$jsonHeader = Join-Path $downloads 'json.hpp'
Get-PinnedFile 'https://raw.githubusercontent.com/nlohmann/json/v3.11.3/single_include/nlohmann/json.hpp' $jsonHeader '9BEA4C8066EF4A1C206B2BE5A36302F8926F7FDC6087AF5D20B417D0CF103EA6'
$includeFolder = Join-Path $cacheRoot 'include/nlohmann'
New-Item -ItemType Directory -Force $includeFolder | Out-Null
Copy-Item -LiteralPath $jsonHeader -Destination (Join-Path $includeFolder 'json.hpp')
Write-Output 'Verified WebView2 SDK 1.0.3537.50 and nlohmann/json 3.11.3.'
