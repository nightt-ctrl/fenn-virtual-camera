# Release integration - 0.0.17

The release combines `files` at `c8018a0` and `fix/live-camera-preview` at
`3b3f677` through merge commits. The cleanup branch includes Nico's camera
engine history through `8bce7bb`. No contributor branch was deleted or rewritten.

The primary plugin is `prototypes/fenn-native-launcher`. The separate
`virtual_webcam_dec15_1080p` directory preserves Nico's earlier snapshot and is
not the release package. Its README points to the current combined plugin.

The plugin and root installer both bundle the same 1080p30 camera DLL:
`9BABA2068C49F3F99581685EC4E9880DEA9F90FA85BE75823518E9330DD5AAE7`.
The native editor, controller, helper, fonts, setup/update scripts, and source DLL
are included in the plugin package. The controller/editor/helper implementation is unchanged by the branch merges;
its existing 0.0.17 build artifacts are reused. Packaging also includes the
Microsoft camera-sample license alongside the existing ImGui and Inter licenses.

Earlier checks include successful native builds, controller protocol smoke
tests, synthetic pipe cancellation regressions, and RGB32/NV12 1920x1080 at
30/1 fps format enumeration. The user confirmed the installed update works.
See CAMERA_OUTPUT_CHECK.md for the distinction between format checks, live
checks, user confirmation, and client compatibility still requiring coverage.
