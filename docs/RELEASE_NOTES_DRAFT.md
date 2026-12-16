# Fenn Virtual Camera - 0.0.17

Public release copy: [Release notes](RELEASE_NOTES.md). Discord copy: [Discord update](DISCORD_UPDATE.md).

Internal preparation record for the current development build. The plugin and camera-engine branches have been combined for 0.0.17. Historical validation and distribution notes are retained below.

## Update log

### Native editor and scenes

- A separate native editor that opens from Fenn and brings an existing editor window forward.
- A modern dark layout with rounded controls, improved spacing, sage selection highlights, and bundled Inter fonts.
- Scenes panel with create, select, rename, and delete controls.
- Image, text, video, webcam, screen capture, and window capture sources.
- Multiple sources per scene, with selection, layer ordering, visibility toggles, and removal. Image sources can also be replaced.
- A scene preview and Properties sidebar for editing the selected source.

### Source controls

- Position X/Y, width, height, opacity, and rotation controls with live preview updates.
- Draggable numeric values: drag left to decrease or right to increase. Double-click or Ctrl+click to enter an exact value.
- Move sources directly in the preview and resize them with corner handles while preserving proportions.
- Rotation-aware selection outlines and resize handles, synchronized with the Properties controls.
- Reset transform restores the source's default fit and position, full opacity, and zero rotation.
- Multiline text sources with editable content, font size, and color/transparency. Text uses the same transforms, ordering, and visibility controls as other sources.

### Inside the Fenn tile

- Live virtual camera output in the expanded tile.
- Quick scene buttons that switch the active scene and stay synchronized with the editor.
- Active scene details, total/visible source counts, and source-type counts.
- Open Editor and Refresh actions, plus camera status and helpful empty/error states.
- Preview capture runs only while the expanded tile is open. Closing the tile leaves enabled virtual camera output running.
- Compact spacing keeps the scene controls and editor action together.

### Camera output and saved work

- 1920 × 1080 at 30 fps camera output, replacing the 640 × 480 prototype output.
- Scene output through the Windows Fenn Virtual Camera, with output continuing after the editor closes.
- Separate Start/Stop preview and Start/Stop virtual camera controls, with hover explanations of each action.
- Saved scenes, source settings, layer order, visibility, selections, and transforms restored on reopening.
- Older scene-file migration, atomic saves, preservation of unreadable scene data, and missing-image replacement handling.
- Tile scene changes preserve pending editor edits and the other saved scene settings.
- Wrapped camera setup/status text that stays inside the editor window.
- A source-only updater for an existing camera installation, bundled with the updated camera DLL.

### Fixes

- Fixed the tile webcam preview freezing when editor preview starts: both now use the helper's shared capture instead of opening separate webcam sessions.
- Fixed helper path comparisons that could restart the current capture helper unnecessarily.
- Added multiple pipe readers per source and cancellable pipe operations for live-input shutdown and scene changes.
- Explicit 1280 × 720 at 30 fps webcam capture request; webcam input resolution is separate from the 1080p camera output.
- Fixed reopening scenes whose webcam source uses automatic device selection.
- Added retries after media capture sessions return a startup/device error, and helper startup when opening or refreshing a tile that needs live capture.
- Fixed oversized tile gaps, selected-control spacing, clipped setup text, and font packaging for the native editor.

## Current build limits

- Windows 11 x64 development build.
- Up to two visible live sources per scene. Each source can serve up to four helper pipe readers.
- The virtual camera advertises 1920x1080 at 30 fps in RGB32 and NV12. Live frame delivery and visual testing of the updated installed build are pending.
- Text uses Segoe UI; font selection, rich text, and alignment controls are not included yet.
- Device removal, unsupported formats, specific video-app compatibility, and performance targets need separate coverage. A driver/API call that never returns is outside the capture retry's recovery behavior.

## Validation and integration notes â€” internal

- Registered image/text camera output passed Start/Stop, restart, and editor-closed checks.
- Tile image refresh, page-close cleanup, scene changes with the editor open/closed, and saved-data preservation were exercised on Windows.
- Physical webcam output reached the tile. The user subsequently confirmed that editor/tile previews work without freezing. The final automated simultaneous-preview run was interrupted; do not describe that run as a pass.
- Synthetic pipe-reader regressions passed silent-server, partial-header, partial-payload, and complete-frame-then-silence cases. Engine-source shutdown times were 30/32/0/0 ms; the prototype run was also below 100 ms in every case.
- The engine DLL built successfully in [GitHub Actions run 49504307293](https://github.com/nightt-ctrl/fenn-virtual-camera/actions/runs/49504307293). Engine cleanup and its regression fixture are on `fix/live-camera-preview`; the updated DLL is bundled on `files`.
- Nico supplied a 1080p prototype on `files` (`47d171a`, `80ae891`, `0f5262d`). Integration keeps the newer shared-capture and cancellation fixes instead of replacing them with his older 0.0.15 snapshot. The combined engine source is on `fix/live-camera-preview` (`3b3f677`); the engine and plugin histories are included in the 0.0.17 release integration.
- Review the existing antivirus detection on the unsigned registration utility and the final installer/distribution package before public distribution. The source-only update did not rerun that utility or change antivirus settings.
- Confirm the combined release artifact, supported Windows/Fenn versions, dependency notices, and intended client apps before announcing general compatibility.

See [camera output checks](CAMERA_OUTPUT_CHECK.md) and the
[prototype README](../prototypes/fenn-native-launcher/README.md) for test details.


## Final user testing confirmation

The user reported that 0.0.17 is working. Public notes credit Nico and Static and include Nico's GitHub, Fenn profile, and Discord username `nicowookie.`. Preparing these notes does not publish a release.
