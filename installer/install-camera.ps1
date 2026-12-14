$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$package = Join-Path $PSScriptRoot 'package'
$dllPackage = Join-Path $package 'VirtualCameraMediaSource.dll'
$enginePackage = Join-Path $package 'FennCameraEngine.exe'
if (-not (Test-Path $dllPackage) -or -not (Test-Path $enginePackage)) {
    & (Join-Path $PSScriptRoot 'build-engine.ps1') -Configuration Release
    if ($LASTEXITCODE -ne 0) { throw 'Camera engine build failed.' }
    $package = Join-Path $PSScriptRoot 'dist'
}

if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
    [Security.Principal.WindowsBuiltInRole]::Administrator)) {
    $ps = (Get-Process -Id $PID).Path
    $quotedScript = '"' + $MyInvocation.MyCommand.Path + '"'
    $child = Start-Process -FilePath $ps -ArgumentList @('-NoProfile','-ExecutionPolicy','Bypass','-File',$quotedScript) -Verb RunAs -WindowStyle Hidden -Wait -PassThru
    if ($child.ExitCode -ne 0) { throw "Elevated camera installation failed ($($child.ExitCode))." }
    exit 0
}

$installDir = Join-Path $env:ProgramFiles 'Fenn\Virtual Camera'
New-Item -ItemType Directory -Force -Path $installDir | Out-Null
Copy-Item (Join-Path $package 'VirtualCameraMediaSource.dll') $installDir -Force
Copy-Item (Join-Path $package 'FennCameraEngine.exe') $installDir -Force

$clsid = '{7B89B92E-FE71-42D0-8A41-E137D06EA184}'
$comPath = "SOFTWARE\Classes\CLSID\$clsid\InprocServer32"
$registry = [Microsoft.Win32.RegistryKey]::OpenBaseKey([Microsoft.Win32.RegistryHive]::LocalMachine, [Microsoft.Win32.RegistryView]::Registry64)
$comKey = $registry.CreateSubKey($comPath)
$comKey.SetValue('', (Join-Path $installDir 'VirtualCameraMediaSource.dll'), [Microsoft.Win32.RegistryValueKind]::String)
$comKey.SetValue('ThreadingModel', 'Both', [Microsoft.Win32.RegistryValueKind]::String)
$comKey.Dispose()
$registry.Dispose()

try {
    & (Join-Path $installDir 'FennCameraEngine.exe') install
    if ($LASTEXITCODE -ne 0) { throw "Virtual camera registration failed ($LASTEXITCODE)." }
    Write-Host 'Fenn Virtual Camera is installed for the current Windows user.'
} catch {
    Remove-Item -Path "Registry::HKEY_LOCAL_MACHINE\Software\Classes\CLSID\$clsid" -Recurse -Force -ErrorAction SilentlyContinue
    throw
}
