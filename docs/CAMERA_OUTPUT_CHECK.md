# Camera output investigation — 2026-12-15

Reviewed Nico's editor/controller commit `89e4839` and camera-engine commit `8bce7bb`. The bundled camera-source DLL matches the latest engine branch package. The editor and controller were rebuilt from the current `files` branch, and plugin 0.0.13 was installed locally. Existing scenes were backed up and preserved; a generated-image scene named **Camera output check** was added with output stopped.

## Verified

- The packaged camera source activates through its COM class factory without registration.
- A Media Foundation source reader receives the generated image as 640 x 480 RGB32 samples.
- Saving `camera_started: false` changes received frames to black; saving `true` resumes the image.
- The reader uses the complete native media type and a supplied sample allocator, following Microsoft's [virtual-camera source test](https://github.com/microsoft/Windows-Camera/blob/master/Samples/VirtualCamera/VirtualCameraTest/MediaSourceUT_Common.cpp).
- Controller smoke checks pass schemas 1–6, refresh, ignored input, failure handling, shutdown, and EOF. Corrected stale smoke-test assumptions about versioned package executable names and the number of page updates.

The isolated test is `prototypes/fenn-native-launcher/camera_source_test.cpp`. It creates its own BMP and scene in a new test directory and refuses to run when a registered SceneFile override could redirect it to user scenes. It does not capture a physical camera or the desktop. Example from the prototype directory with MinGW-w64:

```powershell
g++ -std=c++20 -static -municode -Ibuild camera_source_test.cpp -o build/camera-source-test.exe -lmf -lmfplat -lmfreadwrite -lmfuuid -lole32 -luuid -ladvapi32
./build/camera-source-test.exe camera-engine/package/VirtualCameraMediaSource.dll <new-test-directory>
```

This test confirms the media-source pipeline in-process. It does not prove camera device registration, access from the Windows camera service, capture-helper IPC, or compatibility with Discord, Camera, and other clients.

## Installation blocked

The user approved Windows elevation, but Trend Micro Internet Security displayed **Suspicious File Blocked** for `FennCameraEngine.exe`. No further registration attempt was made. The installer process ended; subsequent read-only checks found neither the camera COM registration nor the Fenn SceneFile registry setting on this PC.

| Package file | SHA-256 |
| --- | --- |
| FennCameraEngine.exe | `5BDD6F1DDFD444389131AF9F957972209B7DACCADCA07FBBC0C89845CE1F590C` |
| VirtualCameraMediaSource.dll | `10CF7D1A962BFB69C5C18D3C575DA9B5C95493399882B5929EF97DE4BCB82AA0` |

The manager is not Authenticode-signed. Its Git blob is `ac9667cc284925cc64725039b78cc7a12774f466`, matching `installer/package/FennCameraEngine.exe` on the engine branch. Matching repository bytes verifies package provenance relative to that repository; it does not establish that the file is safe or the alert is a false positive.

Next: review the registration utility's source/build provenance and resolve the detection with the developer and antivirus vendor. Trend Micro documents a [suspected false-positive submission process](https://helpcenter.trendlife.com/en-us/article/TMKA-14388). No files were submitted externally and no antivirus settings were changed. After that is resolved, test the registered camera with the generated image, then test live inputs separately with explicit capture actions.
