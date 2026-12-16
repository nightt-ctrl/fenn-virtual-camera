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

## Registered camera verification

A subsequent check using the native 64-bit registry API confirmed that the camera is registered and points to the correct Fenn scene file. The earlier PowerShell registry-provider checks used incorrect path syntax; the statement that no registration remained was incorrect. No further installer attempt or antivirus configuration change was used for this verification.

The initially selected scene, Scene 3, was empty and `camera_started` was false. A separate **Camera output check** scene now contains the generated green image and a white text overlay above it. Scene 3 was preserved. Clicking **Start virtual camera** enabled actual device output independently of the preview Start control.

The registered device was enumerated through Media Foundation and consumed by a Windows source-reader client, rather than loading the DLL directly:

| State | Samples received | Maximum green pixels | Maximum white pixels |
| --- | --- | --- | --- |
| Stopped | 30 | 0 | 0 |
| Image enabled | 30 | 204800 | 0 |
| Image and text enabled | 30 | 204479 | 295 |
| Image and text, editor closed | 30 | 204479 | 295 |
| Stopped again with sources retained | 30 | 0 | 0 |
| Restarted | 30 | 204479 | 295 |

All samples were 640 x 480 RGB32. The test scene is left selected with output enabled so it can be inspected in a client. No production engine change was needed to show this image/text scene. Live inputs, capture-helper IPC, and Discord/Zoom/Teams/Camera app behavior remain untested.

`registered_camera_test.cpp` is a read-only client regression check. It activates only an exactly named Fenn virtual camera and refuses scenes with visible live inputs. The fixture mode expects the generated green image and white text described above; black mode expects output to have been stopped through the editor. From the prototype directory:

```powershell
g++ -std=c++20 -static -Ibuild registered_camera_test.cpp -o build/registered-camera-test.exe -lmf -lmfplat -lmfreadwrite -lmfuuid -lole32 -luuid -ladvapi32
./build/registered-camera-test.exe fixture
# After clicking Stop virtual camera:
./build/registered-camera-test.exe black
```

## Antivirus alert

The user approved Windows elevation, but Trend Micro Internet Security displayed **Suspicious File Blocked** for `FennCameraEngine.exe`. No further registration attempt was made. The installer process ended. The alert does not establish which installation steps completed; the correct subsequent registry and device checks above confirm the camera is installed.

| Package file | SHA-256 |
| --- | --- |
| FennCameraEngine.exe | `5BDD6F1DDFD444389131AF9F957972209B7DACCADCA07FBBC0C89845CE1F590C` |
| VirtualCameraMediaSource.dll | `10CF7D1A962BFB69C5C18D3C575DA9B5C95493399882B5929EF97DE4BCB82AA0` |

The manager is not Authenticode-signed. Its Git blob is `ac9667cc284925cc64725039b78cc7a12774f466`, matching `installer/package/FennCameraEngine.exe` on the engine branch. Matching repository bytes verifies package provenance relative to that repository; it does not establish that the file is safe or the alert is a false positive.

Before distribution, review the registration utility's source/build provenance and resolve the detection with the developer and antivirus vendor. Trend Micro documents a [suspected false-positive submission process](https://helpcenter.trendlife.com/en-us/article/TMKA-14388). No files were submitted externally and no antivirus settings were changed. Test live inputs separately with explicit capture actions.

## Shared webcam preview follow-up (0.0.16)

The physical webcam produced nonblack virtual-camera output. Starting the editor
preview exposed a second physical capture session and a helper executable path
comparison that could terminate the active helper. The editor now reads the
helper's shared frames, and filesystem equivalence identifies the current helper.
The helper supports four readers per source. The engine cleanup patch uses
cancellable overlapped pipe reads, and the live reader subsequently closed
cleanly. Synthetic engine regressions stopped in 30/32/0/0 ms for silent,
partial-header, partial-payload, and complete-frame-then-silence fixtures.

The user confirmed that both previews now work without freezing. The final
automated combined-preview run was interrupted and is not counted as a pass.
This does not establish named third-party app compatibility. No scene contents
or camera output settings were changed by the integration test; its temporary
scene selection was restored.

## 1080p integration (0.0.17)

Nico's Dec 15 snapshot (`47d171a`, `80ae891`, `0f5262d`) advertises NV12 and
RGB32 at 1920x1080, 30/1 fps. It also requests 1280x720, 30/1 fps webcam input
and accepts automatic/empty webcam selections in saved scenes. Those changes
are integrated into the current editor/helper instead of using the older
0.0.15 binaries that omit the shared-capture fixes.

The combined engine source is `fix/live-camera-preview` at `3b3f677`. Its
1080p30 output retains the cancellable pipe cleanup and was built by
[Actions run 49738740127](https://github.com/nightt-ctrl/fenn-virtual-camera/actions/runs/49738740127).
The artifact ZIP digest was checked before extracting the DLL. DLL SHA-256:
`9BABA2068C49F3F99581685EC4E9880DEA9F90FA85BE75823518E9330DD5AAE7`.

The no-frame bundled-DLL format probe reports NV12 and RGB32 at 1920x1080,
30/1 fps for both Nico's DLL and the combined DLL. Controller smoke tests pass.
No physical camera or desktop was opened for these checks. Live frame delivery,
visual quality, simultaneous previews, and video-app compatibility for 0.0.17
are left for the user's requested testing.
