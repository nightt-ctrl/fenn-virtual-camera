# Fenn Virtual Camera

Build camera scenes in a native Windows editor, preview the output inside Fenn,
and switch scenes directly from the expanded tile. Fenn Virtual Camera combines
images, text, video, webcams, and screen/window capture into 1920x1080 at 30 fps
virtual camera output.

**Current version: 0.0.17**

The `main` branch contains the installable Fenn plugin at the repository root.
Its [plugin.toml](plugin.toml) runs the bundled Windows launcher in `bin/`. The
[prototype directory](prototypes/fenn-native-launcher/README.md) contains the
source and build instructions. Ongoing plugin development uses `files`.

## Features

### Scenes and sources

- Create, select, rename, and delete scenes.
- Add image, text, video, webcam, screen capture, and window capture sources.
- Arrange sources in layers, select them, change visibility, and remove them.
- Replace image sources without rebuilding the scene.
- Save scenes, source settings, layer order, visibility, selections, and transforms between sessions.

### Native editor

- Modern dark interface with rounded controls, improved spacing, sage highlights, and bundled Inter fonts.
- Scene preview, Scenes panel, Sources panel, and a Properties sidebar.
- Per-source X/Y position, width, height, opacity, and rotation.
- Draggable numeric values: drag left/right to adjust, or double-click / Ctrl+click for exact input.
- Move sources directly in the preview and resize with proportional corner handles.
- Rotation-aware selection outlines and resize handles.
- Reset transform to restore the default fit and position, full opacity, and zero rotation.
- Multiline text with font size, color, and transparency controls.
- Separate preview and virtual camera Start/Stop controls, with hover explanations.

### Inside Fenn

- Live virtual camera preview in the expanded tile.
- Quick scene buttons synchronized with the native editor.
- Active scene details, total/visible source counts, and source-type counts.
- Open Editor and Refresh actions, camera status, and helpful empty/error states.
- Opening the editor brings an existing window forward when one is already running.
- Tile scene changes preserve pending editor edits.
- Closing the expanded tile stops its preview reader while enabled camera output continues.

### Camera output and reliability

- 1920x1080 at 30 fps virtual camera output.
- Enabled camera output continues after closing the editor.
- Shared live capture between editor preview and camera output, preventing competing webcam sessions.
- Cancellable capture-pipe operations for live-input shutdown and scene changes.
- Recovery retries after media capture sessions return a startup/device error.
- Atomic scene saves, older scene-file migration, and preservation of unreadable scene data.
- Bundled camera setup and a source-only updater for an existing installation.

## Requirements and use

- Windows 11 x64 with Fenn.
- Administrator approval for camera setup.
- Up to two visible live sources per scene.
- Webcam input requests 1280x720 at 30 fps; actual capture depends on the device. Camera output is 1920x1080 at 30 fps.
- Text sources use Segoe UI. The editor interface uses Inter.

A complete packaged build bundles the editor, capture helper, camera DLL, and
fonts. End users do not need Visual Studio to run that package. Building from
source requires a C++ toolchain; the camera engine uses MSVC and the Windows SDK.
See the [plugin build and packaging instructions](prototypes/fenn-native-launcher/README.md).

Open the Virtual Camera tile in Fenn, choose **Open Editor**, and create your
scenes. Use **Start preview** for live sources in the editor and **Start virtual
camera** to enable camera output. Select **Fenn Virtual Camera** in your video
app's camera selector. The tile's scene buttons switch the active scene.

## Release log

### 0.0.17 - 1080p output and webcam updates

- Upgraded virtual camera output from 640x480 to 1920x1080 at 30 fps.
- Added an explicit 720p30 webcam input request.
- Fixed reopening scenes with automatic webcam device selection.
- Integrated the 1080p prototype while retaining shared capture and cancellable pipe cleanup.

### 0.0.16 - Shared capture and freeze fixes

- Shared one live capture between the editor and camera clients.
- Fixed the tile preview freezing when editor preview starts.
- Fixed helper executable comparisons that could unnecessarily restart the active helper.
- Added multiple pipe readers per source and cancellable connection/read/write operations.
- Bundled an updater for an existing camera source installation.

### 0.0.15 - Capture recovery

- Added retries after media capture sessions return an error.
- Ensured the capture helper starts when opening or refreshing a tile that needs live sources.

### 0.0.14 - Live Fenn tile

- Added live camera output preview and quick scene switching inside the expanded tile.
- Synchronized tile scene changes with the editor and preserved pending edits.
- Limited tile preview capture to the time the expanded tile is open.

### Earlier development

- Added the native editor, scene management, layered sources, saved scene data, and camera output.
- Added draggable transform values, direct preview movement/resizing, rotation, and text sources.
- Refined rounded controls, spacing, fonts, camera setup text, and button labels/tooltips.

See the [full release notes](docs/RELEASE_NOTES.md) and
[Discord update log](docs/DISCORD_UPDATE.md).

## Development and verification

- [Development guide](docs/DEVELOPMENT.md)
- [Camera output and integration checks](docs/CAMERA_OUTPUT_CHECK.md)
- [Known limitations](docs/KNOWN_LIMITATIONS.md)
- [Architecture](docs/ARCHITECTURE.md)
- [Collaboration](COLLABORATION.md)

## Credits

Developed by Nico and Static

Nico: [GitHub](https://github.com/nicodevelopss) | [Fenn](https://fenn.click/u/nicodevelopss) | Discord: `nicowookie.`

Static: [GitHub](https://github.com/nightt-ctrl) | [Fenn](https://fenn.click/u/static-ctrl) | Discord: `yuhstatic`
