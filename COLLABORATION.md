# Collaboration

| Owner | Branch | Responsibilities |
| --- | --- | --- |
| `nightt-ctrl` | `feature/plugin-sources` | Fenn manifest and controls, native editor and preview UI, scene storage, webcam and screen/window capture, image/GIF/video decoding, text and solid color sources, playback and source cleanup |
| `itznico18` | `feature/camera-engine` | Media Foundation virtual camera and custom media source, D3D11 compositor, transforms and layering, frame scheduling and delivery, engine-side IPC, camera installation/removal |
| Both | `develop` | Frame contracts, IPC, timestamps, formats, identifiers, error handling, build configuration, tests, performance, documentation, and release preparation |

`main` is reserved for stable releases. Both feature branches start from the initial scaffold. Fetch before starting a change, review incoming commits, and raise conflicts with the owner before resolving overlapping changes.

1. Work on your assigned branch and keep commits focused.
2. Commit and push to that branch with documented validation and open questions. The owner requested no new pull requests.
3. Ask the other developer to review shared interface, build, and cross-component changes. Document an agreed interface version before using it as a dependency.
4. Coordinate integration into develop and release merges into main after integration checks.

Use normal pushes. Coordinate before editing another developer's implementation or moving work between branches. Keep credentials and machine-specific build files outside the repository.
