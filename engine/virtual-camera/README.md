# Fenn camera engine bootstrap

The first engine milestone is a Windows 11 x64 Media Foundation software camera. It registers as **Fenn Virtual Camera** for the current Windows user and delivers a 640x480 30 FPS synthetic test pattern. Windows Media Foundation owns the camera lifetime and calls the source DLL when a client opens the device. The editor can close independently.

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

The install script writes COM registration under the current user's registry hive and registers the camera through `MFCreateVirtualCamera`. It does not require administrator rights. Close apps that are using the camera before removing it:

```powershell
pwsh -ExecutionPolicy Bypass -File .\installer\remove-camera.ps1
```

The package output is placed in `installer\dist`. The first run restores the Microsoft C++/WinRT and WIL NuGet packages.

## Current boundary

This bootstrap builds the Media Foundation camera source and registration manager. Runtime device installation and frame delivery still need validation in Windows camera settings and a camera client. It is not yet connected to the Fenn scene/source model: the 640x480 30 FPS test pattern is the only output. Webcam/video/screen capture, D3D11 scene composition, frame-control IPC, dynamic resolution/FPS negotiation, and Fenn Ready/Connected status integration remain follow-up engine work. Do not describe those features as implemented yet.
