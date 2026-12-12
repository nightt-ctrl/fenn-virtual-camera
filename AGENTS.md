# Agent instructions

Build a lightweight, standalone Windows 11 x64 virtual camera for Fenn. Use Fenn's documented plugin protocol and a separate native editor. Keep camera output independent of editor visibility. Exclude OBS dependencies, recording, streaming, AI, and idle background services.

## Ownership and workflow

- `feature/plugin-sources` belongs to `nightt-ctrl` and covers the Fenn controller, editor, scene storage, and source capture and decoding.
- `feature/camera-engine` belongs to `itznico18` and covers native camera registration, rendering, compositing, frame delivery, engine-side IPC, and camera installation and removal.
- Before editing, run `git status --short --branch` and `git fetch --prune origin`. Review incoming changes and check the assigned branch against `origin/develop`. Preserve unrelated changes.
- Commit and push work to the assigned feature branch. The owner requested no new pull requests. Coordinate integration into develop and releases into main with both developers. Avoid direct development commits to main, force pushes, and conflict resolutions that discard a collaborator's work.
- Shared contracts, cross-component design changes, and build changes require both developers' review. Ask before changing another owner's component or finalizing a shared decision. Label test doubles clearly and keep them in tests or prototypes.
- The initial setup ends with the scaffold. Wait for approval before implementing prototypes or production code.

## Coding and verification

Prefer C++20 with MSVC, native Windows APIs, RAII for COM, D3D resources, threads, and Win32 handles, and clear error propagation across process boundaries. Use explicit lifetimes and bounded queues. Never log credentials, frame contents, or sensitive user paths by default.

Capture only after explicit user action. Stop capture promptly, release media resources on stop, and keep raw frames out of JSON. Use supported registration APIs and preserve Windows security settings. Review dependency licenses before adding third-party code.

Use the configure, build, and test commands in [Development](docs/DEVELOPMENT.md). Record the OS, inputs, and actual results of tests in each PR. Treat camera, GPU, and Fenn-host behavior as unverified until exercised on Windows. Keep the relevant documentation current.
