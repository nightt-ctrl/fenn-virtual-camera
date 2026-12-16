param([ValidateSet('Debug','Release')][string]$Configuration = 'Release')
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$msbuild = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe'
if (-not (Test-Path $msbuild)) {
    $vswhere = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path $vswhere) {
        $vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        $candidate = Join-Path $vs 'MSBuild\Current\Bin\MSBuild.exe'
        if (Test-Path $candidate) { $msbuild = $candidate }
    }
}
if (-not (Test-Path $msbuild)) { throw 'Visual Studio 2022 C++ Build Tools are required. Install the Desktop development with C++ workload.' }

$source = Join-Path $repo 'engine\virtual-camera\mf-source'
$manager = Join-Path $repo 'engine\virtual-camera\manager\FennCameraEngine.vcxproj'
$dllProject = Join-Path $source 'VirtualCameraMediaSource.vcxproj'
$cppwinrt = Join-Path $source 'packages\Microsoft.Windows.CppWinRT.3.0.260520.1\bin\'
$restoreArgs = @($dllProject, '/t:Restore', '/p:RestorePackagesConfig=true', "/p:Configuration=$Configuration", '/p:Platform=x64', '/v:minimal')
& $msbuild @restoreArgs
if ($LASTEXITCODE -ne 0) { throw "NuGet restore failed ($LASTEXITCODE)." }

$dllArgs = @($dllProject, "/p:CppWinRTPath=$cppwinrt", "/p:Configuration=$Configuration", '/p:Platform=x64', '/m', '/v:minimal')
& $msbuild @dllArgs
if ($LASTEXITCODE -ne 0) { throw "Media Foundation source build failed ($LASTEXITCODE)." }

$managerArgs = @($manager, "/p:Configuration=$Configuration", '/p:Platform=x64', '/m', '/v:minimal')
& $msbuild @managerArgs
if ($LASTEXITCODE -ne 0) { throw "Camera manager build failed ($LASTEXITCODE)." }

$out = Join-Path $repo 'installer\dist'
New-Item -ItemType Directory -Force -Path $out | Out-Null
Copy-Item (Join-Path $source "x64\$Configuration\VirtualCameraMediaSource.dll") $out -Force
Copy-Item (Join-Path $repo "engine\virtual-camera\manager\x64\$Configuration\FennCameraEngine.exe") $out -Force
Write-Host "Built engine package: $out"
