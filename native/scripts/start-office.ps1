param(
  [ValidateSet('Word', 'Excel', 'PowerPoint', 'all')][string]$OfficeHost = 'Word',
  [switch]$SkipBuild
)
$ErrorActionPreference = 'Stop'

# PowerShell 7 callers can pass a PSModulePath without Windows PowerShell's
# built-in modules. Keep the child build's Get-FileHash and other cmdlets usable.
$originalModulePath = $env:PSModulePath
$env:PSModulePath = [System.IO.Path]::Combine($PSHOME, 'Modules') + ';' + $env:PSModulePath
$nativeRoot = Split-Path -Parent $PSScriptRoot
$repoRoot = Split-Path -Parent $nativeRoot

function Assert-OfficeClosed {
  $running = @(Get-Process WINWORD,EXCEL,POWERPNT -ErrorAction SilentlyContinue)
  if ($running.Count) {
    $names = ($running.ProcessName | Sort-Object -Unique) -join ', '
    throw "Save your documents and close all Office applications before starting the development build. Still running: $names"
  }
}

function Get-OfficeExecutable([string]$ExecutableName) {
  $views = if ([Environment]::Is64BitOperatingSystem) {
    @([Microsoft.Win32.RegistryView]::Registry64, [Microsoft.Win32.RegistryView]::Registry32)
  } else { @([Microsoft.Win32.RegistryView]::Registry32) }
  foreach ($hive in @([Microsoft.Win32.RegistryHive]::CurrentUser, [Microsoft.Win32.RegistryHive]::LocalMachine)) {
    foreach ($view in $views) {
      $base = [Microsoft.Win32.RegistryKey]::OpenBaseKey($hive, $view)
      $key = $null
      try {
        $key = $base.OpenSubKey("SOFTWARE\Microsoft\Windows\CurrentVersion\App Paths\$ExecutableName")
        if ($key) {
          $path = ([string]$key.GetValue('')).Trim('"')
          if ($path -and [System.IO.File]::Exists($path)) { return $path }
        }
      } finally {
        if ($key) { $key.Dispose() }
        $base.Dispose()
      }
    }
  }
  throw "Cannot find $ExecutableName. Install desktop Office, or select an installed host with -OfficeHost."
}

function Get-ExecutableArchitecture([string]$Path) {
  $stream = [System.IO.File]::OpenRead($Path)
  $reader = [System.IO.BinaryReader]::new($stream)
  try {
    if ($reader.ReadUInt16() -ne 0x5A4D) { throw "Invalid executable: $Path" }
    $stream.Position = 0x3C
    $peOffset = $reader.ReadInt32()
    if ($peOffset -lt 64 -or $peOffset -gt $stream.Length - 6) { throw "Invalid PE header: $Path" }
    $stream.Position = $peOffset
    if ($reader.ReadUInt32() -ne 0x00004550) { throw "Invalid PE signature: $Path" }
    switch ($reader.ReadUInt16()) {
      0x014C { return 'x86' }
      0x8664 { return 'x64' }
      default { throw "Only x86 and x64 desktop Office are supported: $Path" }
    }
  } finally { $reader.Dispose() }
}

function Register-DevelopmentAddin([string]$Architecture, [string]$DllPath) {
  $DllPath = [System.IO.Path]::GetFullPath($DllPath)
  $systemFolder = if ($Architecture -eq 'x86' -and [Environment]::Is64BitOperatingSystem) {
    'SysWOW64'
  } elseif ($Architecture -eq 'x64' -and ![Environment]::Is64BitProcess) {
    'Sysnative'
  } else { 'System32' }
  $regsvr = Join-Path $env:SystemRoot "$systemFolder/regsvr32.exe"
  $registration = Start-Process -FilePath $regsvr -ArgumentList @('/s', "`"$DllPath`"") -WindowStyle Hidden -Wait -PassThru
  if ($registration.ExitCode -ne 0) { throw "Development add-in registration failed ($($registration.ExitCode)): $DllPath" }

  # DllRegisterServer writes HKCU only. Verify the registry view Office will use.
  $view = if ($Architecture -eq 'x64') { [Microsoft.Win32.RegistryView]::Registry64 } else { [Microsoft.Win32.RegistryView]::Registry32 }
  $base = [Microsoft.Win32.RegistryKey]::OpenBaseKey([Microsoft.Win32.RegistryHive]::CurrentUser, $view)
  try {
    foreach ($classId in @('{43CBAC91-7DA2-4822-AA34-F01E8A2D3DE8}', '{F0B3D356-A85D-4A41-B578-462BC32B972D}')) {
      $key = $base.OpenSubKey("Software\Classes\CLSID\$classId\InprocServer32")
      try {
        if (!$key -or $key.GetValue('') -ne $DllPath) { throw "Office registration does not point to the development DLL: $DllPath" }
      } finally { if ($key) { $key.Dispose() } }
    }
  } finally { $base.Dispose() }
  Write-Host "Registered $Architecture development add-in: $DllPath"
}

try {
  Assert-OfficeClosed
  $hostNames = if ($OfficeHost -eq 'all') { @('Word', 'Excel', 'PowerPoint') } else { @($OfficeHost) }
  $executableNames = @{ Word = 'WINWORD.EXE'; Excel = 'EXCEL.EXE'; PowerPoint = 'POWERPNT.EXE' }
  $applications = @($hostNames | ForEach-Object {
    $path = Get-OfficeExecutable $executableNames[$_]
    [PSCustomObject]@{ Name = $_; Path = $path; Architecture = (Get-ExecutableArchitecture $path) }
  })
  $architectures = @($applications.Architecture | Sort-Object -Unique)
  foreach ($application in $applications) {
    Write-Host "Found $($application.Name) ($($application.Architecture)): $($application.Path)"
  }

  if (!$SkipBuild) {
    if (!(Test-Path -LiteralPath (Join-Path $repoRoot 'node_modules/.bin/webpack.cmd'))) {
      throw 'Frontend dependencies are missing. Run npm ci in the repository root first.'
    }
    Push-Location $repoRoot
    try {
      & npm.cmd run build:dev
      if ($LASTEXITCODE -ne 0) { throw 'Development editor build failed.' }
      $buildArchitecture = if ($architectures.Count -gt 1) { 'all' } else { $architectures[0] }
      & (Join-Path $PSScriptRoot 'build.ps1') -Architecture $buildArchitecture -SkipUi
    } finally { Pop-Location }
  }

  $index = Join-Path $nativeRoot 'artifacts/web/index.html'
  if (!(Test-Path -LiteralPath $index)) { throw 'Editor assets are missing. Run again without -SkipBuild.' }
  foreach ($architecture in $architectures) {
    $artifactDir = Join-Path $nativeRoot "artifacts/$architecture"
    foreach ($fileName in @('MermaidOfficeAddin.dll', 'MermaidRuntimeProbe.exe')) {
      if (!(Test-Path -LiteralPath (Join-Path $artifactDir $fileName))) { throw "Missing $architecture/$fileName. Run again without -SkipBuild." }
    }
    & (Join-Path $artifactDir 'MermaidRuntimeProbe.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Install Microsoft Edge WebView2 Runtime before testing the add-in.' }
  }

  # The user may have opened Office while the compiler was running.
  Assert-OfficeClosed
  foreach ($architecture in $architectures) {
    Register-DevelopmentAddin $architecture (Join-Path $nativeRoot "artifacts/$architecture/MermaidOfficeAddin.dll")
  }
  foreach ($application in $applications) {
    Start-Process -FilePath $application.Path -WindowStyle Normal | Out-Null
    Write-Host "Started $($application.Name). Create or open a document, then choose Insert > Mermaid > Mermaid Editor."
  }
  Write-Host 'Office will stay open for manual testing. Save and close all Office applications before the next build.'
  Write-Host 'Office now loads this checkout. To restore an installed copy later, close Office and rerun its installer.'
} finally { $env:PSModulePath = $originalModulePath }
