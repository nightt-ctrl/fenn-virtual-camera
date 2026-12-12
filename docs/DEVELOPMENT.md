# Development

## Get the project

After accepting repository access, clone using your own GitHub account:

```powershell
git clone https://github.com/nightt-ctrl/fenn-virtual-camera.git
cd fenn-virtual-camera
git fetch --prune origin
git switch --track origin/feature/camera-engine
```

For the plugin/sources role, substitute `origin/feature/plugin-sources`. Start each session with `git status --short --branch` and `git fetch --prune origin`, then review your branch and incoming changes from `origin/develop`.

## Toolchain and checks

- Windows 11 x64 for native development and integration tests.
- Git and authenticated GitHub access. The GitHub CLI is optional.
- CMake 3.25 or newer, Visual Studio 2022/MSVC C++ Build Tools, and a recent Windows SDK which contains `mfvirtualcamera.h`. Use the x64 Developer PowerShell for native builds.
- A Fenn version with plugin dev mode available. Camera hardware and a compatible client are needed only for the applicable approved tests.

The current CMake scaffold defines zero native targets and registers zero tests. Run this from the repository root to check bootstrap configuration:

```powershell
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

Record exact OS, Fenn version, GPU, and client browser/app versions for integration tests. Measure private memory and process CPU across the controller, editor, engine, and camera host, and report GPU memory separately. The project targets under 30 MB idle, under 150 MB typical active memory with the editor closed, under 5% CPU at basic 1080p30 on suitable hardware, and under 50 ms additional latency. Measure using a documented scene, workload, and machine.

## Prototype sequence after approval

1. Verify a minimal native executable manifest in Fenn. Confirm JSON handshake, tile, click events, editor launch, and shutdown. Save the Fenn version and observed logs.
2. Build a Win32/ImGui editor with a synthetic D3D11 preview texture. Verify reopen, control IPC against a labelled stub, and independent runtime lifetime.
3. Camera-engine owner verifies Media Foundation registration, output test pattern, and cleanup in a compatible client.
4. Run independent image, webcam, local-video, and text source experiments before integration. Request explicit permission before using any physical webcam.

Open PRs against `develop`. Follow [Collaboration](../COLLABORATION.md) for shared changes, release merges, and conflicts.
