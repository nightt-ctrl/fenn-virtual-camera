param([string]$Compiler = 'g++')

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
Push-Location $PSScriptRoot
try {
    $imgui = 'build/imgui'
    if (-not (Test-Path "$imgui/imgui.cpp")) { throw 'Run build-editor.ps1 first.' }
    & $Compiler -std=c++20 -static transform_test.cpp -o build/transform-test.exe
    & './build/transform-test.exe'
    & $Compiler -std=c++20 -static text_source_test.cpp -o build/text-source-test.exe -ld2d1 -ldwrite -lwindowscodecs -lole32 -luuid
    & './build/text-source-test.exe'
    $sources = @(
        'source_storage_test.cpp', "$imgui/imgui.cpp", "$imgui/imgui_draw.cpp",
        "$imgui/imgui_tables.cpp", "$imgui/imgui_widgets.cpp",
        "$imgui/backends/imgui_impl_win32.cpp", "$imgui/backends/imgui_impl_dx11.cpp"
    )
    & $Compiler -std=c++20 -DUNICODE -D_UNICODE -O0 -static -Ibuild "-I$imgui" "-I$imgui/backends" @sources -o build/source-storage-test.exe -ld3d11 -ldxgi -ld3dcompiler -ldwmapi -lgdi32 -lcomdlg32 -lole32 -lwindowscodecs -ld2d1 -ldwrite -luuid
    $testDirectory = Join-Path ([System.IO.Path]::GetTempPath()) ('fenn-source-test-' + [guid]::NewGuid().ToString('N'))
    & './build/source-storage-test.exe' $testDirectory
    Write-Output 'All geometry, text renderer, and source storage checks passed.'
} finally {
    Pop-Location
}
