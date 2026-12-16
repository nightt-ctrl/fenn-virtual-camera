# Fenn Virtual Camera - 0.0.17

Create and arrange camera scenes in the native editor, preview the output in Fenn, and switch scenes directly from the expanded tile.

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

- 1920x1080 at 30 fps camera output, replacing the 640x480 prototype output.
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
- Explicit 1280x720 at 30 fps webcam capture request; webcam input resolution is separate from the 1080p camera output.
- Fixed reopening scenes whose webcam source uses automatic device selection.
- Added retries after media capture sessions return a startup/device error, and helper startup when opening or refreshing a tile that needs live capture.
- Fixed oversized tile gaps, selected-control spacing, clipped setup text, and font packaging for the native editor.

## Requirements and limits

- Windows 11 x64. Camera setup requires administrator approval.
- Camera output: 1920x1080 at 30 fps.
- Webcam input requests 1280x720 at 30 fps; actual capture depends on the device.
- Up to two visible live sources per scene.
- Text uses Segoe UI, with font size, color, and transparency controls.

## Credits

Developed by Nico and Static

Nico: [GitHub](https://github.com/itznico18) | [Fenn](https://fenn.click/u/itznico18) | Discord: `nicowookie.`

Static: [GitHub](https://github.com/nightt-ctrl) | [Fenn](https://fenn.click/u/static-ctrl) | Discord: `yuhstatic`
