#pragma once
#include <windows.h>
#include <stdexcept>

inline constexpr ULONG_PTR tile_scene_command = 0x46454e4e;
struct TileSceneRequest { unsigned index; char name[256]; };

class SceneFileGuard {
    HANDLE mutex = nullptr;
public:
    SceneFileGuard() {
        mutex = CreateMutexW(nullptr, FALSE, L"Local\\FennVirtualCameraSceneFile");
        if (!mutex) throw std::runtime_error("Scene storage is unavailable.");
        const DWORD result = WaitForSingleObject(mutex, 500);
        if (result != WAIT_OBJECT_0 && result != WAIT_ABANDONED) {
            CloseHandle(mutex); mutex = nullptr;
            throw std::runtime_error("Scene storage is busy. Please try again.");
        }
    }
    ~SceneFileGuard() { if (mutex) { ReleaseMutex(mutex); CloseHandle(mutex); } }
    SceneFileGuard(const SceneFileGuard&) = delete;
    SceneFileGuard& operator=(const SceneFileGuard&) = delete;
};
