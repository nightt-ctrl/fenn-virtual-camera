# Shared interfaces proposal

Status is **draft for review by both developers**. Names and field types below are working candidates. This document introduces no runtime contract.

## Fenn host boundary

Stage a manifest with `id`, `name`, `run`, `mode = "live"`, and a documented tile size. Its `run` array can reference an executable path within the plugin folder. The controller reads `hello`, supported control `event` messages, page and layout changes, and `shutdown`. It sends documented `tile`, `page`, `active`, and `log` messages. Reserve stdout for the Fenn protocol and use stderr for diagnostics. See the [Fenn message reference](https://fenn.click/docs/messages).

## Local control boundary

Use a proposed per-user named pipe for bounded, length-prefixed UTF-8 JSON control messages. Version the envelope separately from the Fenn protocol and scene storage. Negotiate the major version on connection, correlate requests and replies with request IDs, and poll a full status snapshot after reconnect before applying incremental updates.

| Draft operation | Purpose |
| --- | --- |
| `hello` | Agree on compatible version and report capabilities. |
| `get_status` | Read camera lifecycle, current scene, source status, last error, and negotiated output settings. |
| `start_camera`, `stop_camera` | Explicit user commands with idempotent success for the current state. |
| `set_scene`, `set_source_visibility` | Select a saved scene and update an individual source. |
| `set_output`, `set_playback` | Request output configuration or playback changes. Reply with accepted state or a structured error. |

Draft error fields are a machine-readable `code`, safe `message`, optional `source_id`, and `retryable`. Draft error cases include unsupported versions and formats, access denied, device lost, missing media, and busy or disconnected peers. Restrict the pipe to local intended principals. Validate message length, settings, and handle exchange before allocating resources.

## Scene, frame, and output data

| Field group | Candidate |
| --- | --- |
| Identifiers | Opaque stable source and scene IDs. A source keeps its ID when renamed or reordered. |
| Source type | Webcam, video, image, GIF, text, display capture, window capture, or solid color. |
| Dimensions and format | Positive width/height, explicit DXGI format, color space/range, and alpha semantics. Start preview/compositing experiments with BGRA8 and evaluate NV12 for camera delivery. |
| GPU compatibility | Include adapter LUID and texture dimensions/format. Import only compatible allocations on the receiving device. |
| Ownership | Producer retains texture ownership and grants a bounded frame lease. In-process transfers use explicit reference lifetimes. Cross-process handles have documented ownership, synchronization, and cleanup. Evaluate NT shared handles with a keyed mutex or fence and a defined timeout. |
| Timestamps | Monotonic 100-ns units relative to an agreed session time origin, plus a frame sequence for gap detection. Wall time stays out of frame scheduling. |
| Transforms | Position and size in output pixels, source-space crop, clockwise rotation, and a defined origin. Normalize order and rounding during joint review. |
| Layering | Explicit layer order, visibility flag, and opacity in `[0,1]`. Define a deterministic tie-breaker. |
| Playback | Playing, paused, stopped, and ended, plus position, duration, seekability, and loop flag where meaningful. |
| Output | Width and height, rational FPS, output pixel format, and camera lifecycle state. Start testing at 720p and 1080p with 30 and 60 FPS candidates. |

Keep decoded frames out of the control pipe. Investigate a bounded latest-frame queue and a shared-memory fallback with explicit stride and buffer size. Joint review must resolve device/context ownership, texture synchronization, timestamp origin, schema compatibility, and the camera-host security boundary before production code depends on this draft.
