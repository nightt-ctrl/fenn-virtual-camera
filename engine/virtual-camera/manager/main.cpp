#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mfapi.h>
#include <mfvirtualcamera.h>
#include <objbase.h>
#include <iostream>
#include <string_view>

#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mf.lib")
#pragma comment(lib, "mfsensorgroup.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "ole32.lib")

namespace {
constexpr wchar_t kCameraName[] = L"Fenn Virtual Camera";
constexpr wchar_t kSourceId[] = L"{7B89B92E-FE71-42D0-8A41-E137D06EA184}";
constexpr GUID kVcamKind = {0xc7f7c57b, 0xdf30, 0x41d0, {0xaf, 0xfc, 0x15, 0x20, 0x1c, 0xdf, 0x92, 0x0d}};
constexpr DWORD kSyntheticSource = 0;

void PrintError(const wchar_t* action, HRESULT hr) {
    std::wcerr << action << L" failed (0x" << std::hex << static_cast<unsigned long>(hr) << L")\n";
}

HRESULT ChangeCamera(bool remove) {
    IMFVirtualCamera* camera = nullptr;
    HRESULT hr = MFCreateVirtualCamera(
        MFVirtualCameraType_SoftwareCameraSource,
        MFVirtualCameraLifetime_System,
        MFVirtualCameraAccess_CurrentUser,
        kCameraName,
        kSourceId,
        nullptr,
        0,
        &camera);
    if (FAILED(hr)) return hr;

    if (remove) {
        camera->Stop();
        hr = camera->Remove();
    } else {
        hr = camera->SetUINT32(kVcamKind, kSyntheticSource);
        if (SUCCEEDED(hr)) hr = camera->Start(nullptr);
        if (FAILED(hr)) camera->Remove();
    }
    camera->Release();
    return hr;
}
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 2 || (std::wstring_view(argv[1]) != L"install" && std::wstring_view(argv[1]) != L"remove")) {
        std::wcerr << L"Usage: FennCameraEngine.exe install|remove\n";
        return 2;
    }

    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool comInitialized = SUCCEEDED(hr);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
        PrintError(L"COM initialization", hr);
        return 1;
    }
    hr = MFStartup(MF_VERSION, MFSTARTUP_FULL);
    if (SUCCEEDED(hr)) {
        hr = ChangeCamera(std::wstring_view(argv[1]) == L"remove");
        MFShutdown();
    }
    if (comInitialized) CoUninitialize();

    if (FAILED(hr)) {
        PrintError(L"Virtual camera operation", hr);
        return 1;
    }
    std::wcout << (std::wstring_view(argv[1]) == L"remove" ? L"Fenn Virtual Camera removed.\n" : L"Fenn Virtual Camera installed.\n");
    return 0;
}
