param(
    [string]$OutputDirectory = (Join-Path $PSScriptRoot 'dist\fenn-native-launcher-check')
)

$ErrorActionPreference = 'Stop'
$plugin = $PSScriptRoot
$bin = Join-Path $OutputDirectory 'bin'
$camera = Join-Path $bin 'camera-engine'
$cameraPackage = Join-Path $camera 'package'
$cameraLicense = Join-Path $plugin '../../third_party/licenses/Microsoft-Windows-Camera-Sample-MIT.txt'

$required = @(
    $cameraLicense,
    (Join-Path $plugin 'build\fenn-native-launcher.exe'),
    (Join-Path $plugin 'build\fenn-editor-check.exe'),
    (Join-Path $plugin 'build\IMGUI-LICENSE.txt'),
    (Join-Path $plugin 'build\fonts\Inter-Regular.ttf'),
    (Join-Path $plugin 'camera-engine\install-camera.ps1'),
    (Join-Path $plugin 'camera-engine\update-camera-source.ps1'), (Join-Path $plugin 'camera-engine\remove-camera.ps1'),
    (Join-Path $plugin 'camera-engine\FennCaptureHost.exe'),
    (Join-Path $plugin 'camera-engine\package\FennCameraEngine.exe'),
    (Join-Path $plugin 'camera-engine\package\VirtualCameraMediaSource.dll')
)
foreach ($file in $required) {
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) {
        throw "Plugin package input is missing: $file"
    }
}

New-Item -ItemType Directory -Force -Path $bin, $cameraPackage | Out-Null
Remove-Item -LiteralPath (Join-Path $bin 'fenn-native-launcher.exe') -Force -ErrorAction SilentlyContinue
Get-ChildItem -LiteralPath $bin -Filter 'fenn-native-launcher-0.0.*.exe' -ErrorAction SilentlyContinue |
    Remove-Item -Force
Copy-Item -LiteralPath (Join-Path $plugin 'plugin.toml') -Destination $OutputDirectory -Force
Copy-Item -LiteralPath (Join-Path $plugin 'build\fenn-native-launcher.exe') -Destination (Join-Path $bin 'fenn-native-launcher-0.0.17.exe') -Force
Copy-Item -LiteralPath (Join-Path $plugin 'build\fenn-editor-check.exe') -Destination (Join-Path $bin 'fenn-editor-0.0.17.exe') -Force
Copy-Item -LiteralPath (Join-Path $plugin 'build\IMGUI-LICENSE.txt') -Destination $bin -Force
Copy-Item -LiteralPath (Join-Path $plugin 'build\fonts') -Destination $bin -Recurse -Force
Copy-Item -LiteralPath (Join-Path $plugin 'camera-engine\install-camera.ps1'),
    (Join-Path $plugin 'camera-engine\update-camera-source.ps1'), (Join-Path $plugin 'camera-engine\remove-camera.ps1') -Destination $camera -Force
Copy-Item -LiteralPath (Join-Path $plugin 'camera-engine\FennCaptureHost.exe') -Destination (Join-Path $camera 'FennCaptureHost-0.0.17.exe') -Force
Copy-Item -LiteralPath (Join-Path $plugin 'camera-engine\package\FennCameraEngine.exe'),
    (Join-Path $plugin 'camera-engine\package\VirtualCameraMediaSource.dll') -Destination $cameraPackage -Force

Copy-Item -LiteralPath $cameraLicense -Destination $camera -Force

Write-Host "Fenn plugin package ready: $OutputDirectory"
