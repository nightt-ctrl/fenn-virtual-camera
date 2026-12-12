# Native Fenn launcher check

This prototype checks native process launch and JSON controls. Click **Ready** to confirm the Fenn connection. Then open the tile's page and click **Open Editor** to open a separate Win32 window with a 16:9 color-bar test image. Closing the window allows it to be opened again.

This milestone uses GDI to draw a fixed test image. ImGui controls and a D3D11 texture preview belong to the next editor milestone.

## Build

From this folder in an x64 Visual Studio Developer PowerShell, run the following. The only source dependency is the MIT-licensed [nlohmann/json 3.12.0 single header](https://github.com/nlohmann/json/releases/tag/v3.12.0).

```powershell
New-Item -ItemType Directory -Force build, build/nlohmann | Out-Null
Invoke-WebRequest https://raw.githubusercontent.com/nlohmann/json/v3.12.0/single_include/nlohmann/json.hpp -OutFile build/nlohmann/json.hpp
cl /nologo /std:c++20 /EHsc /W4 /MT /Ibuild /Fobuild/launcher.obj /Febuild/fenn-native-launcher.exe launcher.cpp
cl /nologo /std:c++20 /EHsc /W4 /MT /Fobuild/editor.obj /Febuild/fenn-editor-check.exe editor.cpp user32.lib gdi32.lib /link /SUBSYSTEM:WINDOWS
python smoke_test.py build/fenn-native-launcher.exe
```

With MinGW-w64, use `g++ -std=c++20 -Wall -Wextra -Wpedantic -O2 -static -Ibuild launcher.cpp -o build/fenn-native-launcher.exe` in place of `cl`. Python is used only for the smoke test.

Build the editor with `g++ -std=c++20 -Wall -Wextra -Wpedantic -O2 -static -municode -mwindows editor.cpp -o build/fenn-editor-check.exe -lgdi32`.

## Run in Fenn

1. Enable Plugin dev mode in Fenn settings.
2. Create a plugin folder named `fenn-native-launcher-check` under `%APPDATA%\Fenn\plugins`. Copy `plugin.toml` into its root and both built executables into its `bin` directory.
3. Add the **Native Launcher Check** tile if needed, open the notch, and click **Ready**. The tile should change to **Connected** and the plugin should log `Native launcher received a Fenn click.`.
4. Remove the prototype folder when finished. The smoke test works independently of a Fenn installation.

The manifest and messages follow the [Fenn manifest](https://fenn.click/docs/manifest) and [message reference](https://fenn.click/docs/messages).

## Verification

- Built a Windows x64 executable with MinGW-w64 GCC 16.2. The protocol smoke test passed, including the click, ignored input, shutdown, and EOF.
- The installed Fenn host discovered the manifest and started the executable. The host log and the running child process confirmed launch.
- A manual click in the running Fenn UI changed the tile from **Ready** to **Connected**. The Fenn log confirmed that the plugin received the click.
- Verified that the native controller opens the editor through a control message, the test image is visible, the window closes and reopens, and controller shutdown leaves the editor open. The Open Editor click inside Fenn still needs a live host check.
