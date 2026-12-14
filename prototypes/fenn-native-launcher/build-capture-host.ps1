$ErrorActionPreference = 'Stop'
$repo = $PSScriptRoot
$vswhere = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) { throw 'Visual Studio 2022 C++ Build Tools are required to build the capture helper.' }
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$devCmd = Join-Path $vs 'Common7\Tools\VsDevCmd.bat'
if (-not (Test-Path $devCmd)) { throw 'Visual Studio C++ build environment was not found.' }
$command = 'call "{0}" -arch=x64 -host_arch=x64 && cl /nologo /std:c++20 /EHsc /W4 /MT /O2 /Ibuild /Icamera-engine camera-engine\capture_host.cpp camera-engine\source_capture.cpp /Febuild\FennCaptureHost.exe /link /SUBSYSTEM:CONSOLE mfplat.lib mfreadwrite.lib mfuuid.lib mf.lib ole32.lib gdi32.lib user32.lib advapi32.lib' -f $devCmd
& cmd.exe /d /s /c $command
if ($LASTEXITCODE -ne 0) { throw "Capture helper build failed ($LASTEXITCODE)." }
Copy-Item -LiteralPath 'build\FennCaptureHost.exe' -Destination 'camera-engine\FennCaptureHost.exe' -Force
Write-Host 'Built the user-session live capture helper.'
