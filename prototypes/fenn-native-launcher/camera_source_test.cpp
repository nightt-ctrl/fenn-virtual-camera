// Isolated bundled-DLL test: no registration, physical camera, or desktop capture.
#define NOMINMAX
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <wrl/client.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>
#include <nlohmann/json.hpp>

using Microsoft::WRL::ComPtr;

// Windows SDK IMFSampleAllocatorControl ABI, absent from older MinGW headers.
// https://learn.microsoft.com/windows/win32/api/mfidl/nn-mfidl-imfsampleallocatorcontrol
struct SampleAllocatorControl : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE SetDefaultAllocator(DWORD, IUnknown*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAllocatorUsage(DWORD, DWORD*, int*) = 0;
};

void require(HRESULT result, const char* step)
{
    if (FAILED(result)) {
        std::cerr << step << " failed: 0x" << std::hex << static_cast<unsigned>(result) << '\n';
        throw result;
    }
}

int wmain(int argc, wchar_t** argv)
{
    if (argc != 3) {
        std::cerr << "Usage: camera-source-test.exe <bundled-DLL> <new-test-directory>\n";
        return 2;
    }
    try {
        // The compositor prefers this registration over FENN_DATA_DIR. Never read a
        // user's real scene or start its live sources during an isolated test.
        DWORD registry_bytes = 0;
        const auto registration = RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Fenn\\Virtual Camera",
            L"SceneFile", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, nullptr, &registry_bytes);
        if (registration != ERROR_FILE_NOT_FOUND && registration != ERROR_PATH_NOT_FOUND) {
            std::cerr << "Isolated test requires no registered SceneFile override.\n";
            return 2;
        }
        const auto dll = std::filesystem::absolute(argv[1]);
        const auto root = std::filesystem::absolute(argv[2]);
        if (std::filesystem::exists(root)) {
            std::cerr << "Choose a new test directory to preserve existing files.\n";
            return 2;
        }
        std::filesystem::create_directories(root);
        _wputenv_s(L"FENN_DATA_DIR", root.c_str());
        const auto fixture = root / L"green.bmp";
        BITMAPFILEHEADER file_header{};
        file_header.bfType = 0x4d42;
        file_header.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
        file_header.bfSize = file_header.bfOffBits + 8 * 8 * 3;
        BITMAPINFOHEADER bitmap_header{};
        bitmap_header.biSize = sizeof(bitmap_header);
        bitmap_header.biWidth = bitmap_header.biHeight = 8;
        bitmap_header.biPlanes = 1;
        bitmap_header.biBitCount = 24;
        std::vector<BYTE> pixels(8 * 8 * 3);
        for (size_t index = 0; index < pixels.size(); index += 3) {
            pixels[index] = 20; pixels[index + 1] = 180; pixels[index + 2] = 20;
        }
        {
            std::ofstream output(fixture, std::ios::binary);
            output.exceptions(std::ios::badbit | std::ios::failbit);
            output.write(reinterpret_cast<const char*>(&file_header), sizeof(file_header));
            output.write(reinterpret_cast<const char*>(&bitmap_header), sizeof(bitmap_header));
            output.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
        }
        const auto encoded_path = fixture.u8string();
        nlohmann::json scene = {
            {"version", 6}, {"selected_scene", 0}, {"next_scene_number", 2}, {"camera_started", true},
            {"scenes", nlohmann::json::array({{
                {"name", "Generated camera test"}, {"selected_source", 0},
                {"sources", nlohmann::json::array({{
                    {"id", "generated-image"}, {"type", "image"}, {"visible", true},
                    {"image_path", std::string(encoded_path.begin(), encoded_path.end())},
                    {"transform", {{"x", 0}, {"y", 0}, {"width", 1920}, {"height", 1080},
                                   {"rotation", 0}, {"opacity", 1}}},
                }})},
            }})},
        };
        auto save = [&](bool started) {
            scene["camera_started"] = started;
            const auto temporary = root / L"scene.tmp";
            { std::ofstream output(temporary); output.exceptions(std::ios::badbit | std::ios::failbit); output << scene.dump(2); }
            if (!MoveFileExW(temporary.c_str(), (root / L"scenes.json").c_str(),
                             MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
                require(HRESULT_FROM_WIN32(GetLastError()), "Save fixture scene");
        };
        save(true);
        require(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "Initialize COM");
        require(MFStartup(MF_VERSION), "Start Media Foundation");
        const auto module = LoadLibraryW(dll.c_str());
        if (!module) require(HRESULT_FROM_WIN32(GetLastError()), "Load bundled DLL");
        const auto get_class = reinterpret_cast<HRESULT(STDAPICALLTYPE*)(REFCLSID, REFIID, void**)>(
            GetProcAddress(module, "DllGetClassObject"));
        if (!get_class) require(E_NOINTERFACE, "Get class factory export");
        CLSID source_id{};
        require(CLSIDFromString(L"{7B89B92E-FE71-42D0-8A41-E137D06EA184}", &source_id), "Source identifier");
        {
            ComPtr<IClassFactory> factory;
            require(get_class(source_id, IID_PPV_ARGS(&factory)), "Create class factory");
            ComPtr<IMFActivate> activation;
            require(factory->CreateInstance(nullptr, IID_PPV_ARGS(&activation)), "Create activation");
            ComPtr<IMFMediaSource> source;
            require(activation->ActivateObject(IID_PPV_ARGS(&source)), "Activate source");
            ComPtr<IMFSourceReader> reader;
            require(MFCreateSourceReaderFromMediaSource(source.Get(), nullptr, &reader), "Create source reader");
            GUID allocator_id{};
            require(CLSIDFromString(L"{DA62B958-3A38-4A97-BD27-149C640C0771}", &allocator_id), "Allocator identifier");
            ComPtr<SampleAllocatorControl> control;
            require(source->QueryInterface(allocator_id, reinterpret_cast<void**>(control.GetAddressOf())), "Get allocator control");
            ComPtr<IMFVideoSampleAllocator> allocator;
            require(MFCreateVideoSampleAllocatorEx(IID_PPV_ARGS(&allocator)), "Create allocator");
            require(control->SetDefaultAllocator(0, allocator.Get()), "Provide allocator");
            // Use the full native media type, including frame rate and stride attributes.
            ComPtr<IMFMediaType> format;
            for (DWORD index = 0; index < 16; ++index) {
                ComPtr<IMFMediaType> candidate;
                if (FAILED(reader->GetNativeMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, index, &candidate))) break;
                GUID subtype{};
                require(candidate->GetGUID(MF_MT_SUBTYPE, &subtype), "Read native subtype");
                if (subtype == MFVideoFormat_RGB32) { format = candidate; break; }
            }
            if (!format) require(MF_E_INVALIDMEDIATYPE, "Find native RGB32 format");
            require(reader->SetStreamSelection(MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE), "Select stream");
            require(reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, format.Get()), "Select RGB32");
            auto read = [&]() {
                // Without consumer pacing 45 frames can finish before the 500 ms reload check.
                Sleep(35);
                ComPtr<IMFSample> sample;
                for (int retry = 0; retry < 10 && !sample; ++retry) {
                    DWORD flags = 0; LONGLONG timestamp = 0;
                    require(reader->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &flags, &timestamp, &sample), "Read sample");
                }
                if (!sample) require(E_FAIL, "Receive sample");
                ComPtr<IMFMediaBuffer> buffer;
                require(sample->ConvertToContiguousBuffer(&buffer), "Get frame buffer");
                BYTE* bytes = nullptr; DWORD length = 0;
                require(buffer->Lock(&bytes, nullptr, &length), "Lock frame");
                size_t green = 0, nonblack = 0;
                for (DWORD index = 0; index + 3 < length; index += 4) {
                    green += bytes[index + 1] > 80 && bytes[index + 1] > bytes[index] + 30 && bytes[index + 1] > bytes[index + 2] + 30;
                    nonblack += bytes[index] > 16 || bytes[index + 1] > 16 || bytes[index + 2] > 16;
                }
                require(buffer->Unlock(), "Unlock frame");
                if (length != 1920 * 1080 * 4) require(E_FAIL, "Validate frame length");
                return std::pair<size_t, size_t>{green, nonblack};
            };
            if (read().first < 200000) require(E_FAIL, "Deliver generated image");
            save(false);
            bool stopped = false;
            for (int retry = 0; retry < 45 && !stopped; ++retry) stopped = read().second == 0;
            if (!stopped) require(E_FAIL, "Stop to black frames");
            save(true);
            bool resumed = false;
            for (int retry = 0; retry < 45 && !resumed; ++retry) resumed = read().first > 200000;
            if (!resumed) require(E_FAIL, "Resume generated image");
            reader.Reset();
            require(source->Shutdown(), "Shut down source");
            source.Reset();
            activation->ShutdownObject();
            activation->DetachObject();
        }
        MFShutdown();
        CoUninitialize();
        // Keep the DLL loaded until process exit: WinRT may retain factory references.
        std::cout << "PASS: image frames, stop-to-black, and resume through the bundled media source.\n";
        return 0;
    } catch (...) { return 1; }
}
