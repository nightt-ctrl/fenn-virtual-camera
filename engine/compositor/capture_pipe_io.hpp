#pragma once
#include <Windows.h>
#include <atomic>

// Drain cancellation before releasing the request's event, OVERLAPPED or buffer.
namespace fenn_capture {
class PipeIo {
    HANDLE event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    bool finish(HANDLE pipe, OVERLAPPED& operation, BOOL immediate, DWORD& bytes,
                const std::atomic<bool>& stopping) {
        if (immediate) return true;
        if (GetLastError() != ERROR_IO_PENDING) return false;
        while (!stopping.load()) {
            const DWORD wait = WaitForSingleObject(event_, 50);
            if (wait == WAIT_OBJECT_0) return GetOverlappedResult(pipe, &operation, &bytes, FALSE) != FALSE;
            if (wait != WAIT_TIMEOUT) break;
        }
        CancelIoEx(pipe, &operation);
        GetOverlappedResult(pipe, &operation, &bytes, TRUE);
        return false;
    }
public:
    PipeIo() = default;
    ~PipeIo() { if (event_) CloseHandle(event_); }
    PipeIo(const PipeIo&) = delete;
    PipeIo& operator=(const PipeIo&) = delete;
    bool connect(HANDLE pipe, const std::atomic<bool>& stopping) {
        if (!event_ || stopping.load()) return false;
        ResetEvent(event_); OVERLAPPED operation{}; operation.hEvent = event_; DWORD bytes = 0;
        const BOOL immediate = ConnectNamedPipe(pipe, &operation);
        if (!immediate && GetLastError() == ERROR_PIPE_CONNECTED) return true;
        return finish(pipe, operation, immediate, bytes, stopping);
    }
    bool transfer(HANDLE pipe, BYTE* data, DWORD length, bool write, const std::atomic<bool>& stopping) {
        if (!event_) return false;
        DWORD offset = 0;
        while (offset < length && !stopping.load()) {
            ResetEvent(event_); OVERLAPPED operation{}; operation.hEvent = event_; DWORD bytes = 0;
            const BOOL immediate = write ? WriteFile(pipe, data + offset, length - offset, &bytes, &operation)
                                         : ReadFile(pipe, data + offset, length - offset, &bytes, &operation);
            if (!finish(pipe, operation, immediate, bytes, stopping) || !bytes) return false;
            offset += bytes;
        }
        return offset == length;
    }
};
}
