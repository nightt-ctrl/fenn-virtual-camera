# Release notes draft

User requirement: when preparing the release announcement and Discord update log,
include all features and improvements added during development, including the
draggable transform values. Keep this list current as work continues. This is a
draft, not an announcement that these features have shipped.

## Features to mention

- Fenn plugin controller with a separate native editor, including opening and reopening the editor from Fenn.
- Expanded Virtual Camera tile dashboard with saved scene details, source/visibility counts, Refresh, and a primary Open Editor action that also brings an existing editor window forward.
- Live media capture retries after a temporary device/startup failure, allowing webcam output to recover without restarting the helper.
- Live virtual camera preview inside the expanded Fenn tile, active only while the page is open, with quick scene buttons that stay synchronized with the editor.
- Compact dashboard spacing so the scene summary and Open Editor action stay together without the oversized header gap.
- Camera setup messages use a separate wrapped line in the native editor, keeping installation/status text inside the window.
- Clearly labeled Start/Stop preview and Start/Stop virtual camera controls, with hover explanations for preview capture and video-app output.
- Modern dark interface with rounded controls, improved spacing, sage selection highlights, and bundled Inter fonts.
- Scenes panel: create, select, rename, and delete scenes.
- Multiple image sources per scene: add, select, replace, reorder, hide/show, and remove sources.
- Text sources with editable multiline text, font size, and color/transparency; the same saved transforms, preview handles, visibility, and ordering as image sources.
- Selected-source image preview and Properties sidebar.
- Per-source position X/Y, width, height, and opacity controls with live preview updates.
- Draggable position and size numbers: drag left to decrease, right to increase; double-click or Ctrl+click to enter an exact value.
- Direct preview manipulation: drag an image to move it, or drag corner handles to resize while preserving proportions, with synced Properties controls.
- Per-source rotation with a draggable angle control and exact number entry; rotated previews, outlines, and resize handles; saved angles and Reset transform returning rotation to zero.
- Reset transform to fit and center the image with full opacity.
- Saved scenes, source order, visibility, selections, and transforms restored after reopening.
- Older scene-file migration, atomic saving, preservation of unreadable scene data, and missing-image replacement handling.
- Image/text scene output verified through the registered Windows virtual camera, including Start/Stop and continued output after closing the editor.

## Before announcing

The bundled media source and registered Windows camera passed generated image/text frame-delivery checks on 2026-12-15, including stopped output, restart, and editor-independent delivery. Live capture inputs and named third-party client compatibility remain unverified. The antivirus alert on the unsigned registration utility still needs review before distribution. See [Camera output investigation](CAMERA_OUTPUT_CHECK.md) for the corrected registration findings and measured results.

Review the completed changes across both developers' branches and update this
list with later additions and fixes. Verify which features are included in the
actual release build. Review Nico's additions, installer behavior, live capture,
and client compatibility before announcing them as supported. Confirm the expanded
tile's preview and scene controls on the supported Fenn host version.
