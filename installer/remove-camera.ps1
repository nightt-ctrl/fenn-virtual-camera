$ErrorActionPreference = 'Stop'
if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
    [Security.Principal.WindowsBuiltInRole]::Administrator)) {
    $ps = (Get-Process -Id $PID).Path
    $quotedScript = '"' + $MyInvocation.MyCommand.Path + '"'
    $child = Start-Process -FilePath $ps -ArgumentList @('-NoProfile','-ExecutionPolicy','Bypass','-File',$quotedScript) -Verb RunAs -WindowStyle Hidden -Wait -PassThru
    if ($child.ExitCode -ne 0) { throw "Elevated camera removal failed ($($child.ExitCode))." }
    exit 0
}
$installDir = Join-Path $env:ProgramFiles 'Fenn\Virtual Camera'
$engine = Join-Path $installDir 'FennCameraEngine.exe'
if (Test-Path $engine) {
    & $engine remove
    if ($LASTEXITCODE -ne 0) { throw "Windows could not remove the virtual camera ($LASTEXITCODE). Close apps using it and retry." }
}
$clsid = '{7B89B92E-FE71-42D0-8A41-E137D06EA184}'
Remove-Item -Path "Registry::HKEY_LOCAL_MACHINE\Software\Classes\CLSID\$clsid" -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item -Path 'Registry::HKEY_LOCAL_MACHINE\Software\Fenn\Virtual Camera' -Recurse -Force -ErrorAction SilentlyContinue
if (Test-Path $installDir) { Remove-Item -Path $installDir -Recurse -Force }
Write-Host 'Fenn Virtual Camera has been removed for the current Windows user.'
