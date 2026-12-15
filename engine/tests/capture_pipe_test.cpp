#include "../compositor/source_capture.h"
#include "../compositor/capture_pipe_io.hpp"
#include <chrono>
#include <iostream>
#include <stdexcept>

using namespace std::chrono_literals;

// Synthetic pipe only: no camera, desktop, scene file or installed registration.
void check(unsigned sent_bytes) {
    const std::string id = "cleanup-test-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(sent_bytes);
    const std::wstring name = L"\\\\.\\pipe\\FennVirtualCameraCapture-" + std::wstring(id.begin(), id.end());
    HANDLE pipe = CreateNamedPipeW(name.c_str(), PIPE_ACCESS_OUTBOUND | FILE_FLAG_OVERLAPPED,
        PIPE_TYPE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, 4096, 4096, 0, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) throw std::runtime_error("Could not create fixture pipe");
    std::atomic<bool> stop{false}, sent{false};
    std::thread server([&] {
        fenn_capture::PipeIo io;
        if (io.connect(pipe, stop)) {
            UINT32 fixture[] = {0x46564D46, 2, 2, 16, 0xff112233, 0xff112233, 0xff112233, 0xff112233};
            if (!sent_bytes || io.transfer(pipe, reinterpret_cast<BYTE*>(fixture), sent_bytes, true, stop)) sent = true;
            while (!stop.load()) std::this_thread::sleep_for(10ms);
        }
        DisconnectNamedPipe(pipe); CloseHandle(pipe);
    });
    bool ready = false, valid = true;
    std::chrono::steady_clock::time_point stopping;
    {
        SourceCapture capture(SourceCapture::Kind::Pipe, {}, {}, id);
        const auto deadline = std::chrono::steady_clock::now() + 2s;
        while (!sent.load() && std::chrono::steady_clock::now() < deadline) std::this_thread::sleep_for(10ms);
        ready = sent.load();
        std::this_thread::sleep_for(100ms);
        if (sent_bytes == 32) {
            const auto frame = capture.LatestFrame();
            valid = frame && frame->width == 2 && frame->height == 2 && frame->rgba.size() == 16;
        }
        stopping = std::chrono::steady_clock::now();
    }
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - stopping);
    stop = true; server.join();
    if (!ready || !valid || elapsed >= 1s) throw std::runtime_error("Pipe frame/cancellation regression");
    std::cout << "Fixture bytes " << sent_bytes << ": stopped in " << elapsed.count() << " ms\n";
}

int main() {
    for (unsigned bytes : {0U, 7U, 20U, 32U}) check(bytes);
}
