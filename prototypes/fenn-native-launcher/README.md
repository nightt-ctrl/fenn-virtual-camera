# Fenn Virtual Camera prototype

Clicking the **Virtual Camera** tile opens its live dashboard. The preview shows the registered virtual camera output while output is enabled. Scene buttons beneath it switch the active scene without opening the editor. **Open Editor** opens or focuses the separate Win32/ImGui editor. The editor checks for the Windows camera installation and offers a bundled first-run installer when needed. Windows asks for administrator approval because the camera source must be registered for the Windows camera service.

The expanded page requests 560 x 600 points and scrolls on smaller host layouts. Its preview reads only Fenn Virtual Camera, publishes a 400-pixel-wide PNG in the plugin data folder about six times per second, and uses Fenn's image-file refresh behavior. Closing the page shuts down that reader and deletes its cached image; it leaves virtual camera output enabled for other clients. A stopped camera shows a clear instruction instead of a stale frame. The controller blocks on input while the page is closed and does no frame or scene polling then.

Scene selection is shared with the camera and editor. An open editor flushes pending changes and applies tile requests through a validated local window message. With the editor closed, the controller updates only the selected scene in the latest saved document under a scene-file mutex and atomic replacement. Opening a modal dialog in the editor temporarily prevents tile scene changes. Scene counts and selections refresh while the page is open. Use Refresh to reconnect an unavailable preview.

The selected image is uploaded as an immutable RGBA8 D3D11 texture and displayed with the Dear ImGui DX11 backend. The editor handles window resizing, pauses rendering when minimized, and reports graphics failures in a dialog.

Use the Sources panel's **+** button, choose **Image**, and click **Add source** to choose a PNG, JPEG, or BMP file. The editor copies the image into Fenn's plugin data folder, where the Windows camera service can read it, then decodes it into the editor preview. The image retains its aspect ratio and alpha channel. Failed loads and cancellation preserve the current image. Imported images are limited to 40 megapixels and 16384 pixels per side. Animation, EXIF orientation, and color-profile processing are future work.

The **Scenes** panel lets you create, select, rename, and delete scenes. Each scene keeps its own sources and their visibility settings. At least one scene is kept. Use the Scenes panel's edit button to rename the selected scene. The add and delete buttons create and remove scenes.

The **Sources** panel can add still images, editable text, a webcam, video files, the full desktop, or a selected window. Images and video files are copied into the plugin data folder so the Windows camera service can read them. Video accepts MP4, MOV, WMV, and AVI files supported by Windows Media Foundation and loops when playback ends. Pick a physical webcam from the webcam source's device list; Fenn Virtual Camera is excluded to prevent capture recursion. A scene can use up to two live inputs at once. Window capture lists visible windows; keep the selected window open. Press **Start preview** in Scene preview to see a live composite. Press **Start virtual camera** to enable scene frames on Fenn Virtual Camera; select that camera in a video app to receive the output. **Stop virtual camera** switches its frames to black. Image replacement, source ordering, visibility, and transforms are saved with the scene.

## Build

Build the controller from this folder in an x64 Visual Studio Developer PowerShell using the following commands. It uses the MIT-licensed [nlohmann/json 3.12.0 single header](https://github.com/nlohmann/json/releases/tag/v3.12.0). The editor additionally uses Dear ImGui.

```powershell
New-Item -ItemType Directory -Force build, build/nlohmann | Out-Null
Invoke-WebRequest https://raw.githubusercontent.com/nlohmann/json/v3.12.0/single_include/nlohmann/json.hpp -OutFile build/nlohmann/json.hpp
cl /nologo /std:c++20 /EHsc /W4 /MT /Ibuild /Fobuild/launcher.obj /Febuild/fenn-native-launcher.exe launcher.cpp /link user32.lib mf.lib mfplat.lib mfreadwrite.lib mfuuid.lib ole32.lib uuid.lib windowscodecs.lib
python smoke_test.py build/fenn-native-launcher.exe
```

With MinGW-w64, use `g++ -std=c++20 -Wall -Wextra -Wpedantic -O2 -static -Ibuild launcher.cpp -o build/fenn-native-launcher.exe -luser32 -lmf -lmfplat -lmfreadwrite -lmfuuid -lole32 -luuid -lwindowscodecs` in place of `cl`. Python is used only for the smoke test.

For the editor, run `./build-editor.ps1`. It uses MinGW-w64 when available and falls back to Visual Studio 2022 C++ Build Tools. The script fetches Dear ImGui v1.92.5, checks its commit ID, builds the editor, and copies its MIT license beside the binary. The reviewed revision is `6d910d5487d11ca567b61c7824b0c78c569d62f0`.

## Run in Fenn

1. On the developer PC, build the controller and editor, then run `package-plugin.ps1`.
2. Copy the generated `dist/fenn-native-launcher-check` folder into `%APPDATA%\Fenn\plugins` on each Windows 11 x64 PC with Fenn. The folder contains the plugin, camera engine, fonts, and first-run installer.
3. Enable Plugin dev mode in Fenn settings, add the **Virtual Camera** tile if needed, and click it to open the live preview and scene controls. On first install, choose **Install camera** and approve the Windows prompt. The dashboard's **Open Editor** button reopens the editor after you close it. The plugin id remains `fenn-native-launcher-check`, preserving its existing placement and scene-data directory.

The manifest and messages follow the [Fenn manifest](https://fenn.click/docs/manifest), [views reference](https://fenn.click/docs/views), and [message reference](https://fenn.click/docs/messages).

## Shared plugin package

The shared package includes the editor, controller, Windows camera DLL, camera manager, and setup/removal scripts. Build the controller and editor first, then run `package-plugin.ps1` to stage a portable plugin folder. Copy that folder to `%APPDATA%\Fenn\plugins\fenn-native-launcher-check` on another Windows 11 x64 PC with Fenn. The camera setup is included; the first install requires one administrator approval. No Visual Studio, source checkout, or separate engine download is needed on the receiving PC.

## Verification

- Header positioning: camera setup feedback appears on a separate wrapped line beneath the scene/status controls. Removed the repeated installation-success prefix. Built the editor and visually checked setup-failure and installed states using an isolated layout fixture, including the minimum-width window; both messages remained inside the content area. The fixture supplied status text without running the camera installer.

- Camera output (2026-12-15): the direct-DLL image check and a client consuming the registered Windows virtual camera passed. The registered device delivered 30 RGB32 frames at 640 x 480 containing the generated image and white text overlay, including after the editor closed. Stop returned black frames and Start restored the composite. The initial selected scene was empty with output stopped. Correct native registry checks confirmed installation; earlier registry-provider checks were incorrect. The antivirus alert on the unsigned registration utility still needs review before distribution. See [the investigation record and test commands](../../docs/CAMERA_OUTPUT_CHECK.md). Live inputs and named third-party clients remain unverified.

- Dashboard update: the controller built without compiler warnings and the protocol smoke test passed saved-scene summaries for schemas 1–5, missing/corrupt scene handling, refresh, small-tile layout, ignored input, editor launch failure, shutdown, and EOF. Installed Fenn reloaded the new Virtual Camera manifest and controller without view parse errors. User screenshots confirmed that the page rendered, but the nested header row expanded and pushed the scene card and editor button below the fold. The header is now flat, with reduced spacing. Final visual confirmation of the compact layout and editor-button testing in the host overlay remain pending; the native UI tool did not expose that overlay as a targetable window.

- Built a Windows x64 executable with MinGW-w64 GCC 16.2. The protocol smoke test passed, including the click, ignored input, shutdown, and EOF.
- The installed Fenn host discovered the manifest and started the executable. The host log and the running child process confirmed launch.
- A manual click in the running Fenn UI changed the tile from **Ready** to **Connected**. The Fenn log confirmed that the plugin received the click.
- Verified that the native controller opens the first editor through a control message, the test image is visible, the window closes and reopens, and controller shutdown leaves the editor open. The user confirmed the Open Editor button works inside Fenn.
- Built and visually verified the ImGui/D3D11 preview, maximized resize, close, and reopen through the installed controller. The previous Open Editor button flow was confirmed in Fenn; the connected-tile click behavior still needs a live host check. The updated preview uses hardware D3D11; automatic recovery from device removal is pending.
- Verified Open Image with a generated 240 x 360 portrait PNG through the native picker. The preview matched its dimensions and aspect ratio. Cancel and an unreadable PNG both preserved the previous preview, with an inline error for the unreadable file.
- Verified that Sources displays the portrait PNG filename, Visible hides and restores the preview, and Remove clears both the source and preview.
- Verified creating a second scene, renaming it, switching back to a first scene with a hidden image, restoring its visibility, and deleting the second scene. The first scene retained its image, and the final scene's Delete control was disabled.
- Verified scene storage in an isolated FENN_DATA_DIR. Reopening restored names, image paths, visibility, and selection. A missing image remained listed, could be replaced, and the replacement persisted. Invalid JSON displayed an error and was preserved after an attempted scene edit.
- Verified migration from a version 1 scene with a hidden image and an empty scene. Added a second image, moved it up and down, reopened the editor, changed visibility, and removed individual sources including the final source. Saved version 2 data retained stable source IDs, ordering, selection, and each source's visibility.

## Scene storage

Scene names, ordered source lists, image paths, source visibility, and scene/source selection autosave after changes. The versioned JSON file is stored at `FENN_DATA_DIR/scenes.json` when Fenn provides that environment variable. A standalone editor uses `%APPDATA%/Fenn/plugin-data/fenn-native-launcher-check/scenes.json`. Updates to the plugin executables preserve this data.

Writes stage a temporary file beside the destination and replace the saved file atomically. If saving fails, the editor shows an error and offers **Retry Save**. An unreadable or unsupported scene file is preserved and autosave is paused. Back up and repair that file before reopening the editor.

Saved images load when their source is selected. If a file is missing or unreadable, its source remains listed with an error. use **Replace image** to select a replacement, or remove that source. Visibility and other scenes are preserved. Images are referenced in place and are not copied into the plugin data folder.

## Multiple image sources

The editor preview composites all visible sources and shows live video, webcam, desktop, and window frames after Start. The installed camera engine reads the saved scene and composites still-image, text, video, webcam, desktop, and window sources with their order, visibility, transparency, and transforms. GIF playback is not implemented. Source order is stored top-first.

The scene file remains version 6. Existing version 1–5 scenes load automatically, preserving names, paths, visibility, and the active scene. The next successful autosave writes version 6. Each source has a stable identifier that stays with it through selection, reordering, file replacement, and reopening the editor. Webcam device selection is an optional per-source field, so older scenes continue using the default available webcam until one is selected.

## Editor layout

The preview toolbar uses **Start preview / Stop preview** for live inputs in the editor and **Start virtual camera / Stop virtual camera** for output to video apps. Hover either button for a state-specific explanation. Images and text already display without starting live preview; stopping preview leaves enabled camera output running, while stopping the virtual camera sends black frames to clients.

Built and visually verified all four button labels and hover explanations in the installed editor using an image/text-only scene. Returned the toolbar to preview stopped and virtual camera output enabled after the check.

The editor bundles Inter 4.1 Regular and SemiBold with graphite panels and restrained sage selection states. A large source preview sits above compact Scenes and Sources lists. The Properties sidebar contains the selected source's controls: a thumbnail and replacement action for images, or content, font size, and color for text, plus visibility and transforms for either type. Hover the toolbar icons for their action names.

The camera setup control registers the virtual camera on Windows. Position, size, rotation, and opacity edit the selected source on the editor's 1920 x 1080 canvas. The engine applies these transforms to all saved source types in its camera output.

The design review used [unslop by Damir Sokolovsky](https://heydamir.design/unslop), licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

Verified the redesigned interface at its default width and a narrower window width. The Properties visibility control and bottom-panel source selection updated saved scene data correctly. The add-source popup opened the native image picker, and cancellation preserved the scene.

The bundled Inter fonts are unchanged files from [Inter 4.1](https://github.com/rsms/inter/releases/tag/v4.1), distributed under the SIL Open Font License in `assets/fonts/LICENSE.txt`. The build script copies them to `build/fonts`; ship that folder beside the editor executable. List rows use fixed 40-point heights with 14-point text insets, 8-point gaps, and rounded selection states. Toolbar buttons use 36-point squares and a 10-point corner radius.

## Image transforms

Position X/Y uses pixels from the top-left of the 1920 x 1080 preview canvas. Size W/H is independent per axis, with positive dimensions up to 16384 pixels. Position supports negative coordinates and values up to 16384 pixels in either direction. Images are clipped to the canvas. Opacity combines with the image's existing alpha channel.

Drag any position or size value left to decrease it or right to increase it (one canvas pixel per mouse pixel). Double-click or Ctrl+click a value to type an exact number. Both dragging and typing respect the same bounds.

In the selected-source preview, drag the image to move it or drag a corner handle to resize it. Resizing preserves its current proportions and keeps the opposite corner fixed, with pixel rounding. The Properties values update as you drag and autosave normally. Hidden or unavailable images cannot be manipulated; use the numeric controls to bring off-canvas images back into view.

Verified preview dragging on Windows with an isolated 800 x 400 image transform: moving updated X/Y, bottom-right resizing produced 962 x 481, and top-left resizing produced 854 x 427 while retaining the bottom-right anchor. Reopening restored the final placement and dimensions. Geometry regression tests cover all four corner anchors, proportional resizing, movement, and extreme coordinate/size bounds.

Rotation uses degrees from -180 to 180 around the image center; positive values turn clockwise. Drag the Rotation number (0.5 degrees per mouse pixel), or double-click/Ctrl+click to type an angle. X/Y continues to describe the unrotated image rectangle. The preview outline, corner handles, hit testing, and proportional resizing follow the rotated image. Opposite-corner anchoring allows subpixel rounding when saved integer positions change.

Verified rotation on Windows: scrubbing to 45 degrees rotated the preview and handles; movement and proportional corner resizing worked at that angle; exact entry of -30 degrees persisted after reopening; Reset transform restored zero rotation. Geometry tests cover rotated hit testing, every corner at seven angles, fixed opposite corners, bounds, and invalid angles. An isolated D3D11 WARP integration check passed rotated quad geometry, rotation save/load and replacement preservation, version 3 migration to zero rotation, and invalid-angle file preservation.

New images and images from older scene files initially fit and center on the canvas. **Reset transform** restores this fit, zero rotation, and full opacity. Replacing a file preserves the source's existing transform. Missing images retain saved transforms so a replacement can restore their placement.

Version 6 stores each source type, its file path or capture target, optional transform, and image or text settings. Version 1–5 files remain readable; older transforms default to zero rotation. Invalid values pause autosave to preserve the original file. Edits autosave after a short debounce and pending changes flush when the editor closes.

Run the geometry regression test from this directory with `g++ -std=c++20 transform_test.cpp -o build/transform-test.exe`, then run `build/transform-test.exe`.

Verified on Windows with a 480 x 240 PNG: changing X to 200, size to 960 x 480, and opacity to 50% updated the preview and saved JSON. Reopening restored those values, and Reset transform restored the fitted 1920 x 960 image at (0, 60) with full opacity. Geometry tests passed. An isolated D3D11 WARP integration check also passed legacy migration, independent source transforms, pending-save flush, replacement preservation, alpha/clipping draw commands, and preservation of invalid saved data.

## Text sources

Choose **Text** in the Sources + menu. The Properties sidebar provides multiline text, a draggable font size (8–256 pixels), and a color picker with alpha. Text uses the Windows Segoe UI font with DirectWrite and Direct2D, rendered into a transparent RGBA texture. No third-party library or online service is added. The prototype build links the Windows dwrite and d2d1 libraries.

Text supports the existing source ordering, visibility, scene selection, position, size, rotation, opacity, and preview movement/resize handles. The preview still displays one selected source. Text edits retain the source's position, rotation, opacity, and scaling; content and font-size changes update its natural width/height. Reset transform restores the text's native size, centers it, resets rotation, and restores full opacity. Text color alpha multiplies with source opacity.

Edits render after a short debounce; pending text edits render and save on close or source/scene changes. Version 6 stores the text and style without an image path or raw pixels. Earlier scene versions migrate as image sources. Invalid saved text settings preserve the original scene file and pause autosave.

Text is limited to 4096 UTF-8 bytes. Lines wrap at 1912 pixels; rendered textures must fit 4096 pixels per side and eight megapixels. Reduce the size or line count if an inline rendering error appears. Empty text remains an editable, transparent source. Font selection, rich text, and alignment controls are future work.

After building, run `./test-sources.ps1` (or pass `-Compiler <path-to-g++>`) for geometry, native text rasterization, mixed-source storage, earlier-schema migration, and invalid-data preservation checks. Tests create a unique temporary scene directory, leaving user scene data untouched.

Verified on Windows with an isolated mixed-source scene: added Text through the Sources menu, changed its content to Fenn Camera, scrubbed font size from 64 to 96, changed color, moved/resized the text in the preview, set rotation to 20 degrees and opacity to 50%, and hid the source. Reopening restored all settings and the hidden state. Showing the source restored the transformed preview; Reset transform returned to centered native dimensions, zero rotation, and full source opacity. The geometry, text pixel/color/alpha, multiline, input validation, source storage, legacy migration, and close-time edit checks passed.

## Tile preview verification

Run `python tile_preview_test.py build/fenn-native-launcher.exe` with an enabled image/text-only test scene on an installed Fenn virtual camera. It checks live PNG publication and updates, the image component in the page, removal of the cache on page close, inactivity while closed, and clean shutdown without changing camera output. The expanded dashboard uses Fenn's documented image and chips controls. Preview failures and scene-write failures remain visible in the dashboard.

Verified live image refresh and page-close cleanup against the installed camera; shutdown completed in 16 ms in the integration run. Controller smoke tests passed schema 1–6 summaries, closed-editor scene changes, invalid scene indices, and preservation of other saved data. Open-editor scene switching was exercised in both directions with the scene contents and output flag preserved. The installed Fenn overlay displayed the camera image and scene buttons; final full-page layout feedback is recorded separately from these protocol tests.

### Webcam recovery check (0.0.15)

Scene 3 had a visible webcam with output enabled, but the tile received black
frames. Opening the saved webcam device stalled. Restarting only the capture
helper restored nonblack frames through the registered camera; the diagnostic
reader shut down cleanly. The capture worker now retries failed media sessions
with a 500 ms interruptible backoff. Opening or refreshing the tile also ensures
the live capture helper is running when the selected scene needs it. No scene
settings, camera registration, or engine IPC contract changed.

This recovers capture sessions that return an error. A driver/API call that never
returns is not covered by the retry; that case may still require restarting the
capture helper or camera client. The physical-webcam tile check confirmed
nonblack output after helper restart, without saving or displaying camera frames
outside the local preview.

With the rebuilt helper, the registered webcam output again produced nonblack
pixels. That follow-up reader did not finish shutdown within four seconds and
was terminated. The camera engine's pipe-reader destructor joins a blocking
ReadFile worker without cancelling it. That result prompted the engine cleanup described below; image/text-only
shutdown passed previously.

### Shared capture and engine cleanup (0.0.16)

The editor now consumes the capture helper pipe instead of opening a second
webcam session. Each source supports four simultaneous pipe clients sharing one
capture. Raw frames remain in local native pipe buffers, with a single latest
frame per capture. Named-pipe reads, writes, and connection waits use overlapped
I/O and drain cancellation before releasing their buffers and events. Synthetic
regression tests cover silent servers, partial headers, partial payloads, and a
complete frame followed by silence.

The editor compares helper executable identities using filesystem equivalence,
so differing slash styles no longer cause Start preview to terminate the active
helper. Superseded helper processes are waited on using SYNCHRONIZE access.

Engine cleanup source: `fix/live-camera-preview`, commit `0f97dc9`.
The DLL was built by GitHub Actions run `49504307293` and the ZIP SHA-256 verified
before extraction. DLL SHA-256:
`A794282BD94FB144F7C0FBEDF6292A2C761B5C83365A9518E0E87193D4665CF0`.
`update-camera-source.ps1` updates an existing source registration and reloads
the Windows camera service when needed, without running the registration manager.

The updated live webcam reader closed cleanly in the integration check. The user
then confirmed that starting the editor preview no longer freezes the tile.
The final automated combined-preview run was interrupted, so that run is not
recorded as a pass. Original scene contents and camera output state were
preserved, and the prior scene selection was restored after the test.

### Nico prototype integration (0.0.17)

The incoming `virtual_webcam_dec15_1080p` prototype contains a 1080p30 engine DLL,
a webcam-input 720p30 request, and acceptance of automatic/empty webcam device
selection in saved scenes. Its 0.0.15 editor/helper snapshot predates shared
capture and pipe cancellation. The active prototype remains this directory;
0.0.17 integrates the capture/validation changes while retaining the 0.0.16
fixes. The combined engine source is `fix/live-camera-preview` at `3b3f677`.

The advertised output is 1920x1080 at 30/1 fps for both RGB32 and NV12. Webcam
input remains 1280x720 at 30/1 fps. `camera_format_test.cpp` enumerates a bundled
DLL's formats without reading frames or changing registration. Registered and
isolated frame tests now expect 1920x1080. Visual and video-app testing of the
installed 0.0.17 build is left to the user as requested.
