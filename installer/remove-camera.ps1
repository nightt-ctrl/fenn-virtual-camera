$ErrorActionPreference = 'Stop'
$installDir = Join-Path $env:LOCALAPPDATA 'Fenn\VirtualCamera'
$engine = Join-Path $installDir 'FennCameraEngine.exe'
if (Test-Path $engine) {
    & $engine remove
    if ($LASTEXITCODE -ne 0) { throw "Windows could not remove the virtual camera ($LASTEXITCODE). Close apps using it and retry." }
}
$clsid = '{7B89B92E-FE71-42D0-8A41-E137D06EA184}'
Remove-Item -Path "Registry::HKEY_CURRENT_USER\Software\Classes\CLSID\$clsid" -Recurse -Force -ErrorAction SilentlyContinue
if (Test-Path $installDir) { Remove-Item -Path $installDir -Recurse -Force }
Write-Host 'Fenn Virtual Camera has been removed for the current Windows user.'
