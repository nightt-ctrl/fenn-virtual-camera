# Architecture

The separate editor window is the project default. The individual process boundaries and data-plane choices below are proposals for joint review.

| Path | Purpose | Owner |
| --- | --- | --- |
| `plugin/manifest/` | Package manifest source. Stage `plugin.toml` at the root of the installed plugin folder. | Plugin/sources |
| `plugin/controller/`, `plugin/settings/` | Translate Fenn lifecycle events into local control operations and report status. Store plugin settings under `FENN_DATA_DIR`. | Plugin/sources |
| `editor/ui/`, `editor/properties/`, `editor/scenes/` | Win32/ImGui user interface, source editing, and versioned scene configuration. | Plugin/sources |
| `editor/preview/` | Render an engine preview or a clearly labelled test texture. Release preview resources when the window closes. | Plugin/sources |
| `engine/sources/` | Webcam, video, image, GIF, text, screen/window, and solid color inputs. Manage decode, looping, playback, and capture resources. | Plugin/sources |
| `engine/compositor/` | D3D11 frame synchronization, scene transforms, alpha blending, and composition. | Camera engine |
| `engine/virtual-camera/` | Media Foundation registration, custom camera source, and frame delivery. | Camera engine |
| `shared/` | Versioned C++ interfaces, protocol definitions, and value types after review. | Shared |
| `installer/` | Camera install/remove and packaging. Camera integration is owned by the engine developer and release packaging is shared. | Camera engine and shared |
| `tests/`, `benchmarks/`, `prototypes/` | Automated checks, measurements, and independent experiments. | Shared, respecting component boundaries |
| `third_party/` | Reviewed dependencies and license notices. | Shared |

Fenn launches the controller and exchanges UTF-8 JSON lines over stdin/stdout. The controller opens the editor in response to a user action. A proposed per-user named pipe carries commands and status to the camera engine. The camera engine would manage active output independently, so closing the editor releases the preview while the camera remains active. The source engine supplies frames to the compositor and only acquires a webcam or screen/window in response to an explicit user action.

The proposed preview/data path uses D3D11 textures on a compatible adapter. Investigate shared handles for cross-process preview and camera delivery. Keep CPU copies bounded where a fallback is necessary.

Primary references

- [Fenn docs](https://fenn.click/docs) and [manifest](https://fenn.click/docs/manifest)
- [Dear ImGui](https://github.com/ocornut/imgui) and [Direct3D 11](https://learn.microsoft.com/en-us/windows/win32/direct3d11/atoc-dx-graphics-direct3d-11)
- [Windows Graphics Capture](https://learn.microsoft.com/en-us/windows/uwp/audio-video-camera/screen-capture) and [Media Foundation](https://learn.microsoft.com/en-us/windows/win32/medfound/microsoft-media-foundation-sdk)
- [Windows Camera samples](https://github.com/microsoft/Windows-Camera) and [MFCreateVirtualCamera](https://learn.microsoft.com/en-us/windows/win32/api/mfvirtualcamera/nf-mfvirtualcamera-mfcreatevirtualcamera)
