## Fenn Virtual Camera â€” Development Update

**Editor & scenes**
- Modern native editor with rounded controls, improved spacing, and Inter fonts
- Create, rename, delete, and switch scenes
- Image, text, video, webcam, screen capture, and window capture sources
- Arrange layers, show/hide sources, remove them, and replace images

**Source editing**
- Position, size, opacity, and rotation controls
- Draggable numbers: drag left/right to adjust, or double-click / Ctrl+click for exact values
- Move sources directly in the preview and resize with proportional corner handles
- Rotation-aware selection handles and Reset transform
- Multiline text with font size, color, and transparency controls
- Scenes and source settings saved between sessions

**Fenn tile & camera**
- 1920 × 1080 at 30 fps virtual camera output
- Live virtual camera preview inside the expanded tile
- Quick scene switching synchronized with the editor
- Active scene details, source counts, Refresh, and Open Editor
- Separate preview and virtual camera buttons with hover explanations
- Enabled virtual camera output continues after closing the editor or tile

**Fixes**
- Fixed the webcam tile freezing when editor preview starts
- Shared capture between the editor and camera output
- Improved live-input cleanup, scene switching, and recovery from capture errors
- Fixed spacing, selected controls, clipped status text, and bundled fonts
- Safer scene saves and preservation of unreadable scene data

Current development limits: Windows 11 x64 and two visible live sources per scene. Webcam input requests 720p30, feeding 1080p30 camera output. Final testing and release packaging are still in progress.
