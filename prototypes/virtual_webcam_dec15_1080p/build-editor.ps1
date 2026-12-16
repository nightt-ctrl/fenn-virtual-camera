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
        'editor.cpp', 'camera-engine/source_capture.cpp', "$imgui/imgui.cpp", "$imgui/imgui_draw.cpp",
        "$imgui/imgui_tables.cpp", "$imgui/imgui_widgets.cpp",
        "$imgui/backends/imgui_impl_win32.cpp", "$imgui/backends/imgui_impl_dx11.cpp"
    )
    $compilerCommand = Get-Command $Compiler -ErrorAction SilentlyContinue
    if ($compilerCommand) {
        & $Compiler -std=c++20 -O2 -static -municode -mwindows -Ibuild "-I$imgui" "-I$imgui/backends" @sources -o build/fenn-editor-check.exe -ld3d11 -ldxgi -ld3dcompiler -ldwmapi -lgdi32 -lcomdlg32 -lole32 -lwindowscodecs -ld2d1 -ldwrite -luuid -lshell32 -ladvapi32 -lmf -lmfplat -lmfreadwrite -lmfuuid
        if ($LASTEXITCODE -ne 0) { throw "Editor build failed ($LASTEXITCODE)." }
    } else {
        $vswhere = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
        if (-not (Test-Path $vswhere)) { throw "Compiler '$Compiler' was not found and Visual Studio 2022 Build Tools are unavailable." }
        $vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        $devCmd = Join-Path $vs 'Common7\Tools\VsDevCmd.bat'
        if (-not (Test-Path $devCmd)) { throw 'Visual Studio C++ build environment was not found.' }
        $clSources = @('editor.cpp', 'camera-engine\source_capture.cpp', "$imgui\imgui.cpp", "$imgui\imgui_draw.cpp",
            "$imgui\imgui_tables.cpp", "$imgui\imgui_widgets.cpp",
            "$imgui\backends\imgui_impl_win32.cpp", "$imgui\backends\imgui_impl_dx11.cpp")
        $command = 'call "{0}" -arch=x64 -host_arch=x64 && cl /nologo /std:c++20 /EHsc /W4 /MT /O2 /DUNICODE /D_UNICODE /Ibuild /I"{1}" /I"{1}\backends" {2} /Febuild\fenn-editor-check.exe /link /SUBSYSTEM:WINDOWS d3d11.lib dxgi.lib d3dcompiler.lib dwmapi.lib gdi32.lib comdlg32.lib ole32.lib windowscodecs.lib d2d1.lib dwrite.lib uuid.lib shell32.lib advapi32.lib mf.lib mfplat.lib mfreadwrite.lib mfuuid.lib' -f $devCmd, $imgui, ($clSources -join ' ')
        & cmd.exe /d /s /c $command
        if ($LASTEXITCODE -ne 0) { throw "Editor build failed ($LASTEXITCODE)." }
    }
    Copy-Item "$imgui/LICENSE.txt" 'build/IMGUI-LICENSE.txt'
    New-Item -ItemType Directory -Force 'build/fonts' | Out-Null
    Copy-Item 'assets/fonts/*' 'build/fonts'
} finally {
    Pop-Location
}
