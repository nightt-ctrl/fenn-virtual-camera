// Read-only Windows client test. Activates only the registered Fenn virtual camera.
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
#include <cwctype>
#include <string>
#include <nlohmann/json.hpp>

using Microsoft::WRL::ComPtr;

void require(HRESULT result, const char* step)
{
    if (FAILED(result)) {
        std::cerr << step << " failed: 0x" << std::hex << static_cast<unsigned>(result) << '\n';
        throw result;
    }
}

void check_fixture_scene(bool expect_black)
{
    wchar_t path[32768]{};
    DWORD bytes = sizeof(path);
    const auto result = RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Fenn\\Virtual Camera",
        L"SceneFile", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, path, &bytes);
    require(HRESULT_FROM_WIN32(result), "Read registered SceneFile");
    if (std::filesystem::file_size(path) > 1024 * 1024) throw E_INVALIDARG;
    const auto saved = nlohmann::json::parse(std::ifstream(path));
    const auto& scene = saved.at("scenes").at(saved.at("selected_scene").get<size_t>());
    if (saved.value("camera_started", false) == expect_black) {
        std::cerr << "Set output to the requested state in the editor first.\n";
        throw E_INVALIDARG;
    }
    // Do not accidentally start capture from a saved webcam/desktop/video scene.
    for (const auto& source : scene.at("sources")) {
        if (!source.at("visible").get<bool>()) continue;
        const auto type = source.at("type").get<std::string>();
        if (type != "image" && type != "text") {
            std::cerr << "Use an image/text-only test scene; live-input capture is excluded.\n";
            throw E_INVALIDARG;
        }
    }
}

int main(int argc, char** argv)
{
    if (argc != 2 || (std::string(argv[1]) != "black" && std::string(argv[1]) != "fixture")) {
        std::cerr << "Usage: registered-camera-test.exe black|fixture\n"
                     "fixture expects the documented green image with white text overlay.\n";
        return 2;
    }
    const bool expect_black = std::string(argv[1]) == "black";
    try {
        check_fixture_scene(expect_black);
        require(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "Initialize COM");
        require(MFStartup(MF_VERSION), "Start Media Foundation");
        {
            ComPtr<IMFAttributes> attributes;
            require(MFCreateAttributes(&attributes, 1), "Create enumeration attributes");
            require(attributes->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
                MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID), "Select video category");
            IMFActivate** devices = nullptr;
            UINT count = 0;
            require(MFEnumDeviceSources(attributes.Get(), &devices, &count), "Enumerate video sources");
            ComPtr<IMFActivate> selected;
            unsigned matches = 0;
            for (UINT index = 0; index < count; ++index) {
                wchar_t* raw = nullptr;
                UINT length = 0;
                if (SUCCEEDED(devices[index]->GetAllocatedString(MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME, &raw, &length))) {
                    std::wstring name(raw, length);
                    CoTaskMemFree(raw);
                    for (auto& character : name) character = std::towlower(character);
                    if (name == L"fenn virtual camera" || name == L"fenn virtual camera (windows virtual camera)") {
                        selected = devices[index];
                        ++matches;
                    }
                }
                devices[index]->Release();
            }
            CoTaskMemFree(devices);
            if (matches != 1) {
                std::cerr << "Expected exactly one Fenn Virtual Camera; found " << matches << '\n';
                return 2;
            }
            ComPtr<IMFMediaSource> source;
            require(selected->ActivateObject(IID_PPV_ARGS(&source)), "Activate registered Fenn camera");
            ComPtr<IMFAttributes> options;
            require(MFCreateAttributes(&options, 1), "Create reader options");
            require(options->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE), "Enable RGB conversion");
            ComPtr<IMFSourceReader> reader;
            require(MFCreateSourceReaderFromMediaSource(source.Get(), options.Get(), &reader), "Create camera reader");
            ComPtr<IMFMediaType> chosen;
            for (DWORD index = 0; index < 32; ++index) {
                ComPtr<IMFMediaType> candidate;
                if (FAILED(reader->GetNativeMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, index, &candidate))) break;
                GUID subtype{};
                require(candidate->GetGUID(MF_MT_SUBTYPE, &subtype), "Read native subtype");
                if (subtype == MFVideoFormat_RGB32) { chosen = candidate; break; }
            }
            if (!chosen) {
                require(reader->GetNativeMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, &chosen), "Get native format");
                require(chosen->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32), "Request RGB32");
            }
            require(reader->SetStreamSelection(MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE), "Select stream");
            require(reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, chosen.Get()), "Select RGB32");
            UINT width = 0, height = 0;
            require(MFGetAttributeSize(chosen.Get(), MF_MT_FRAME_SIZE, &width, &height), "Read dimensions");
            unsigned frames = 0;
            size_t maximum_green = 0, maximum_white = 0, maximum_nonblack = 0;
            for (unsigned attempt = 0; attempt < 60 && frames < 30; ++attempt) {
                ComPtr<IMFSample> sample;
                DWORD flags = 0;
                LONGLONG timestamp = 0;
                require(reader->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &flags, &timestamp, &sample), "Read camera frame");
                if (!sample) continue;
                ComPtr<IMFMediaBuffer> buffer;
                require(sample->ConvertToContiguousBuffer(&buffer), "Get frame buffer");
                BYTE* pixels = nullptr;
                DWORD length = 0;
                require(buffer->Lock(&pixels, nullptr, &length), "Lock frame");
                size_t green = 0, white = 0, nonblack = 0;
                for (DWORD index = 0; index + 3 < length; index += 4) {
                    green += pixels[index + 1] > 80 && pixels[index + 1] > pixels[index] + 30 && pixels[index + 1] > pixels[index + 2] + 30;
                    white += pixels[index] > 200 && pixels[index + 1] > 200 && pixels[index + 2] > 200;
                    nonblack += pixels[index] > 16 || pixels[index + 1] > 16 || pixels[index + 2] > 16;
                }
                require(buffer->Unlock(), "Unlock frame");
                maximum_green = std::max(maximum_green, green);
                maximum_white = std::max(maximum_white, white);
                maximum_nonblack = std::max(maximum_nonblack, nonblack);
                ++frames;
            }
            reader.Reset();
            source->Shutdown();
            source.Reset();
            selected->ShutdownObject();
            selected->DetachObject();
            std::cout << "Registered camera: " << width << 'x' << height << ", frames=" << frames
                      << ", green=" << maximum_green << ", white=" << maximum_white
                      << ", nonblack=" << maximum_nonblack << '\n';
            if (frames != 30 || width != 1920 || height != 1080) return 3;
            if (expect_black ? maximum_nonblack != 0 : maximum_green < 200000 || maximum_white < 100) return 4;
        }
        MFShutdown();
        CoUninitialize();
        std::cout << "PASS: " << (expect_black ? "stopped output" : "image and text scene output") << '\n';
        return 0;
    } catch (...) { return 1; }
}
