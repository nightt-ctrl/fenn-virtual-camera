#pragma once

#include <Windows.h>
#include <atomic>
#include <filesystem>
#include <mutex>
#include <memory>
#include <string>
#include <thread>
#include <vector>

class SourceCapture {
public:
    enum class Kind { Video, Webcam, Screen, Window, Pipe };
    struct Frame { std::vector<BYTE> rgba; UINT width = 0; UINT height = 0; };

    SourceCapture(Kind kind, std::filesystem::path path = {}, std::wstring windowTitle = {},
                  std::string sourceId = {});
    ~SourceCapture();
    SourceCapture(const SourceCapture&) = delete;
    SourceCapture& operator=(const SourceCapture&) = delete;

    std::shared_ptr<const Frame> LatestFrame();

private:
    void Run();
    void RunMediaFoundation();
    void RunDesktopCapture();
    void RunPipe();
    void Publish(std::vector<BYTE>&& pixels, UINT width, UINT height);

    Kind m_kind;
    std::filesystem::path m_path;
    std::wstring m_windowTitle;
    std::string m_sourceId;
    std::atomic<bool> m_stopping{false};
    std::thread m_thread;
    std::mutex m_frameMutex;
    std::shared_ptr<const Frame> m_frame;
};
