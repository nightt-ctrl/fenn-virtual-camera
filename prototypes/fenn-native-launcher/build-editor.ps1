param(
    [string]$Compiler = 'g++'
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
Push-Location $PSScriptRoot
try {
    $imgui = 'build/imgui'
    $revision = '6d910d5487d11ca567b61c7824b0c78c569d62f0'
    if (-not (Test-Path "$imgui/.git")) {
        git clone --depth 1 --branch v1.92.5 https://github.com/ocornut/imgui.git $imgui
    }
    if ((git -C $imgui rev-parse HEAD) -ne $revision) {
        throw 'Dear ImGui checkout does not match the reviewed revision.'
    }
    $sources = @(
        'editor.cpp', "$imgui/imgui.cpp", "$imgui/imgui_draw.cpp",
        "$imgui/imgui_tables.cpp", "$imgui/imgui_widgets.cpp",
        "$imgui/backends/imgui_impl_win32.cpp", "$imgui/backends/imgui_impl_dx11.cpp"
    )
    & $Compiler -std=c++20 -O2 -static -municode -mwindows -Ibuild "-I$imgui" "-I$imgui/backends" @sources -o build/fenn-editor-check.exe -ld3d11 -ldxgi -ld3dcompiler -ldwmapi -lgdi32 -lcomdlg32 -lole32 -lwindowscodecs -ld2d1 -ldwrite -luuid
    Copy-Item "$imgui/LICENSE.txt" 'build/IMGUI-LICENSE.txt'
    New-Item -ItemType Directory -Force 'build/fonts' | Out-Null
    Copy-Item 'assets/fonts/*' 'build/fonts'
} finally {
    Pop-Location
}
