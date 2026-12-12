# Fenn Virtual Camera

A Windows 11 x64 plugin in development. A lightweight Fenn tile controls a virtual camera that combines webcams, video, images, animated GIFs, text, screen or window capture, and solid colors. The planned output is selectable in Discord, Zoom, Microsoft Teams, Google Meet, and other compatible apps. The project runs independently of OBS and excludes recording, streaming, AI, and always-running background services.

This repository contains the initial scaffold and design proposals. Live capture, camera registration, and app compatibility will be validated in later milestones.

## Components

- **Fenn controller** — Start or stop output, open the native editor, change scenes, toggle sources, and show status or errors.
- **Native editor** — Win32, Dear ImGui, and D3D11 for scene management, source properties, transforms, layering, and preview.
- **Source engine** — Capture and decode inputs, manage playback, and release resources when idle.
- **Camera and rendering engine** — Composite frames on the GPU and deliver them through a Media Foundation virtual camera. Its lifecycle is independent of the editor window.

See [Architecture](docs/ARCHITECTURE.md), [Draft protocol](docs/PROTOCOL.md), [Development](docs/DEVELOPMENT.md), [Known limitations](docs/KNOWN_LIMITATIONS.md), and [Collaboration](COLLABORATION.md).

## Development

Native builds will require Git, CMake, MSVC with the Desktop development with C++ workload, and a Windows SDK containing `mfvirtualcamera.h`. Visual Studio 2022 Build Tools and Windows SDK 10.0.22621.0 or newer are the proposed initial baseline. Start on your assigned branch, as described in [Development](docs/DEVELOPMENT.md).
