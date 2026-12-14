# Fenn camera engine bootstrap

The engine is a Windows 11 x64 Media Foundation software camera. It registers as **Fenn Virtual Camera** for the current Windows user and composites the selected Fenn scene at 640x480 30 FPS using a Direct3D 11 renderer. The compositor currently supports still images and text, alpha, visibility, layer order, position, scale, and rotation. Windows Media Foundation owns the camera lifetime and calls the source DLL when a client opens the device. The editor can close independently; scene changes are reloaded while output is running.

The media source and frame generator are adapted from Microsoft's Windows-Camera virtual camera sample under the MIT license. See [the included notice](../../third_party/licenses/Microsoft-Windows-Camera-Sample-MIT.txt). The native manager, packaging scripts, and Fenn integration path are project code.

## Build and install

For a ready-to-install package, run this on Windows 11 x64:

```powershell
pwsh -ExecutionPolicy Bypass -File .\installer\install-camera.ps1
```

The installer uses the prebuilt binaries in `installer\package` and does not require Visual Studio. To rebuild from source, install Visual Studio 2022 C++ Build Tools and a Windows SDK containing `mfvirtualcamera.h`, then run:

```powershell
pwsh -ExecutionPolicy Bypass -File .\installer\build-engine.ps1
pwsh -ExecutionPolicy Bypass -File .\installer\install-camera.ps1
```

The installer requests administrator approval, places the camera source where the Windows Frame Server can load it, and registers the camera through `MFCreateVirtualCamera`. System COM registration is required for a custom Media Foundation camera. Close apps that are using the camera before removing it:

```powershell
pwsh -ExecutionPolicy Bypass -File .\installer\remove-camera.ps1
```

The package output is placed in `installer\dist`. The first run restores the Microsoft C++/WinRT and WIL NuGet packages.

## Current boundary

Webcam/video/screen/window capture sources, GIF playback, camera controls inside the Fenn editor, IPC status reporting, and resolution/FPS negotiation remain follow-up work. The custom Media Foundation source and D3D11 composition are project code; the activation and sample stream lifecycle are adapted from the MIT-licensed Microsoft sample above.
