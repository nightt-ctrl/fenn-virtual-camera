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

$installDir = Join-Path $env:LOCALAPPDATA 'Fenn\VirtualCamera'
New-Item -ItemType Directory -Force -Path $installDir | Out-Null
Copy-Item (Join-Path $package 'VirtualCameraMediaSource.dll') $installDir -Force
Copy-Item (Join-Path $package 'FennCameraEngine.exe') $installDir -Force

$clsid = '{7B89B92E-FE71-42D0-8A41-E137D06EA184}'
$comKey = "Registry::HKEY_CURRENT_USER\Software\Classes\CLSID\$clsid\InprocServer32"
New-Item -Path $comKey -Force | Out-Null
Set-Item -Path $comKey -Value (Join-Path $installDir 'VirtualCameraMediaSource.dll')
Set-ItemProperty -Path $comKey -Name ThreadingModel -Value 'Both'

try {
    & (Join-Path $installDir 'FennCameraEngine.exe') install
    if ($LASTEXITCODE -ne 0) { throw "Virtual camera registration failed ($LASTEXITCODE)." }
    Write-Host 'Fenn Virtual Camera is installed for the current Windows user.'
} catch {
    Remove-Item -Path "Registry::HKEY_CURRENT_USER\Software\Classes\CLSID\$clsid" -Recurse -Force -ErrorAction SilentlyContinue
    throw
}
