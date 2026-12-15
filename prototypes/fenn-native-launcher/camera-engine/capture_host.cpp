#include "source_capture.h"
#include "capture_pipe_io.hpp"
#include <nlohmann/json.hpp>
#include <sddl.h>
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <thread>

using nlohmann::json;

namespace {
constexpr UINT32 frame_magic = 0x46564D46;
constexpr size_t max_scene_bytes = 1024 * 1024;
constexpr DWORD max_frame_bytes = 32 * 1024 * 1024;

struct FrameHeader { UINT32 magic, width, height, bytes; };
struct CaptureDescription {
    std::string id;
    SourceCapture::Kind kind;
    std::filesystem::path path;
    std::wstring window_title;
    std::wstring webcam_device;

    bool operator==(const CaptureDescription& other) const {
        return id == other.id && kind == other.kind && path == other.path &&
            window_title == other.window_title && webcam_device == other.webcam_device;
    }
};

std::wstring environment_value(const wchar_t* name) {
    const DWORD length = GetEnvironmentVariableW(name, nullptr, 0);
    if (!length) return {};
    std::wstring result(length, L'\0');
    const DWORD written = GetEnvironmentVariableW(name, result.data(), length);
    if (!written || written >= length) return {};
    result.resize(written);
    return result;
}

std::filesystem::path scene_file() {
    const auto data = environment_value(L"FENN_DATA_DIR");
    if (!data.empty()) return std::filesystem::path(data) / L"scenes.json";
    const auto appdata = environment_value(L"APPDATA");
    if (!appdata.empty()) return std::filesystem::path(appdata) / L"Fenn/plugin-data/fenn-native-launcher-check/scenes.json";
    return {};
}

std::wstring utf8_to_wide(const std::string& value) {
    if (value.empty()) return {};
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), nullptr, 0);
    if (length <= 0) return {};
    std::wstring result(length, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), result.data(), length);
    return result;
}

std::vector<CaptureDescription> selected_captures(const std::filesystem::path& scenePath) {
    std::vector<CaptureDescription> result;
    try {
        if (scenePath.empty() || !std::filesystem::is_regular_file(scenePath) ||
            std::filesystem::file_size(scenePath) > max_scene_bytes) return result;
        const auto document = json::parse(std::ifstream(scenePath));
        const auto version = document.at("version").get<int>();
        if (version < 5 || version > 6) return result;
        const auto& scenes = document.at("scenes");
        const auto selected = document.at("selected_scene").get<size_t>();
        if (!scenes.is_array() || selected >= scenes.size()) return result;
        for (const auto& source : scenes.at(selected).at("sources")) {
            if (!source.at("visible").get<bool>()) continue;
            const auto type = source.at("type").get<std::string>();
            CaptureDescription capture{};
            capture.id = source.at("id").get<std::string>();
            if (capture.id.empty() || capture.id.size() > 64) continue;
            if (type == "video") {
                capture.kind = SourceCapture::Kind::Video;
                capture.path = std::filesystem::path(utf8_to_wide(source.at("file_path").get<std::string>()));
                if (!capture.path.is_absolute()) continue;
            } else if (type == "webcam") {
                capture.kind = SourceCapture::Kind::Webcam;
                if (source.contains("webcam_device"))
                    capture.webcam_device = utf8_to_wide(source.at("webcam_device").get<std::string>());
            }
            else if (type == "screen") capture.kind = SourceCapture::Kind::Screen;
            else if (type == "window") {
                capture.kind = SourceCapture::Kind::Window;
                capture.window_title = utf8_to_wide(source.at("window_title").get<std::string>());
                if (capture.window_title.empty()) continue;
            } else continue;
            result.push_back(std::move(capture));
            if (result.size() == 2) break;
        }
    } catch (...) { }
    return result;
}

class PipePublisher {
public:
    explicit PipePublisher(CaptureDescription description) : m_description(std::move(description)) {
        for (unsigned client = 0; client < max_clients; ++client)
            m_threads.emplace_back(&PipePublisher::Run, this);
    }
    ~PipePublisher() {
        m_stopping.store(true);
        for (auto& thread : m_threads) if (thread.joinable()) thread.join();
    }
    PipePublisher(const PipePublisher&) = delete;
    PipePublisher& operator=(const PipePublisher&) = delete;

private:
    void Run() {
        const std::wstring pipeName = L"\\\\.\\pipe\\FennVirtualCameraCapture-" +
            std::wstring(m_description.id.begin(), m_description.id.end());
        PSECURITY_DESCRIPTOR descriptor = nullptr;
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P(A;;GA;;;SY)(A;;GA;;;LS)(A;;GA;;;OW)", SDDL_REVISION_1, &descriptor, nullptr)) return;
        SECURITY_ATTRIBUTES security{sizeof(security), descriptor, FALSE};
        fenn_capture::PipeIo io;
        while (!m_stopping.load()) {
            HANDLE pipe = CreateNamedPipeW(pipeName.c_str(), PIPE_ACCESS_OUTBOUND | FILE_FLAG_OVERLAPPED,
                PIPE_TYPE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, max_clients, 256 * 1024, 4096, 0, &security);
            if (pipe == INVALID_HANDLE_VALUE) break;
            const bool connected = io.connect(pipe, m_stopping);
            if (connected && !m_stopping.load()) Stream(pipe);
            DisconnectNamedPipe(pipe);
            CloseHandle(pipe);
        }
        LocalFree(descriptor);
    }

    void Stream(HANDLE pipe) {
        std::shared_ptr<SourceCapture> capture;
        {
            std::lock_guard lock(m_captureMutex);
            capture = m_capture.lock();
            if (!capture) {
                capture = std::make_shared<SourceCapture>(m_description.kind, m_description.path,
                    m_description.window_title, m_description.id, m_description.webcam_device);
                m_capture = capture;
            }
        }
        fenn_capture::PipeIo io;
        std::shared_ptr<const SourceCapture::Frame> previous;
        while (!m_stopping.load()) {
            const auto frame = capture->LatestFrame();
            if (!frame || frame == previous) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                continue;
            }
            const uint64_t bytes = static_cast<uint64_t>(frame->width) * frame->height * 4;
            if (!frame->width || !frame->height || bytes > max_frame_bytes || frame->rgba.size() != bytes) break;
            FrameHeader header{frame_magic, frame->width, frame->height, static_cast<UINT32>(bytes)};
            if (!io.transfer(pipe, reinterpret_cast<BYTE*>(&header), sizeof(header), true, m_stopping) ||
                !io.transfer(pipe, const_cast<BYTE*>(frame->rgba.data()), header.bytes, true, m_stopping)) break;
            previous = frame;
        }
    }

    CaptureDescription m_description;
    std::atomic<bool> m_stopping{false};
    static constexpr unsigned max_clients = 4;
    std::vector<std::thread> m_threads;
    std::mutex m_captureMutex;
    std::weak_ptr<SourceCapture> m_capture;
};
}

int wmain() {
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\FennVirtualCameraCaptureHost");
    if (!mutex) return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) { CloseHandle(mutex); return 0; }
    const auto path = scene_file();
    std::map<std::string, std::pair<CaptureDescription, std::unique_ptr<PipePublisher>>> publishers;
    auto emptySince = std::chrono::steady_clock::now();
    while (true) {
        const auto captures = selected_captures(path);
        std::map<std::string, CaptureDescription> desired;
        for (const auto& capture : captures) desired.emplace(capture.id, capture);

        for (auto iter = publishers.begin(); iter != publishers.end();) {
            const auto wanted = desired.find(iter->first);
            if (wanted == desired.end() || !(wanted->second == iter->second.first)) iter = publishers.erase(iter);
            else ++iter;
        }
        for (const auto& [id, capture] : desired) {
            if (!publishers.contains(id)) {
                publishers.emplace(id, std::make_pair(capture, std::make_unique<PipePublisher>(capture)));
            }
        }
        if (publishers.empty()) {
            if (std::chrono::steady_clock::now() - emptySince > std::chrono::seconds(10)) break;
        } else emptySince = std::chrono::steady_clock::now();
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    publishers.clear();
    ReleaseMutex(mutex);
    CloseHandle(mutex);
    return 0;
}
