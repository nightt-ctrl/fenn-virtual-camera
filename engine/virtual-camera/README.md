# Fenn camera engine bootstrap

The engine is a Windows 11 x64 Media Foundation software camera. It registers as **Fenn Virtual Camera** and composites the selected Fenn scene at 1920x1080 30 FPS using a Direct3D 11 renderer. It supports still images, text, video files, a webcam, full-desktop capture, and window capture, with alpha, visibility, layer order, position, scale, and rotation. The bundled `FennCaptureHost.exe` runs in the signed-in user's desktop session and captures video, webcam, desktop, or window frames only while a video app is using the virtual camera. It sends latest frames through a per-source named pipe to the camera service, allowing the editor to close while output continues. The host stops when the selected scene has no live inputs. Windows Media Foundation owns the camera lifetime and reloads scene changes while output is running.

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

GIF playback, selecting among multiple webcams, camera status reporting inside the editor, and resolution/FPS negotiation remain follow-up work. A scene can run up to two live inputs simultaneously. Webcam selection currently uses the first available Windows camera other than Fenn Virtual Camera. The camera service reads the Fenn scene file registered during setup; the installer grants LocalService read access to that plugin data folder. Imported images and videos are copied into that folder. The custom capture host, Media Foundation source, and D3D11 composition are project code; the activation and sample stream lifecycle are adapted from the MIT-licensed Microsoft sample above.
