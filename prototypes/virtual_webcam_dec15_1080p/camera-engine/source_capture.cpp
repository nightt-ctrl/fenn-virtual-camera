#include "source_capture.h"

#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <propvarutil.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cwchar>

using Microsoft::WRL::ComPtr;

namespace {
struct WindowSearch { const std::wstring* title; HWND match; };

BOOL CALLBACK find_capture_window(HWND window, LPARAM parameter) {
    auto* search = reinterpret_cast<WindowSearch*>(parameter);
    if (!IsWindowVisible(window) || IsIconic(window) || GetWindow(window, GW_OWNER)) return TRUE;
    const int length = GetWindowTextLengthW(window);
    if (length <= 0 || length > 512) return TRUE;
    std::wstring title(static_cast<size_t>(length) + 1, L'\0');
    const int copied = GetWindowTextW(window, title.data(), length + 1);
    if (copied <= 0) return TRUE;
    title.resize(copied);
    if (_wcsicmp(title.c_str(), search->title->c_str()) == 0 ||
        title.find(*search->title) != std::wstring::npos) {
        search->match = window;
        return FALSE;
    }
    return TRUE;
}

HWND find_capture_window(const std::wstring& title) {
    HWND window = FindWindowW(nullptr, title.c_str());
    if (window && IsWindowVisible(window) && !IsIconic(window)) return window;
    WindowSearch search{&title, nullptr};
    EnumWindows(find_capture_window, reinterpret_cast<LPARAM>(&search));
    return search.match;
}

bool capture_window(HWND window, HDC destination, UINT width, UINT height) {
    RECT bounds{};
    if (!GetWindowRect(window, &bounds) || bounds.right <= bounds.left || bounds.bottom <= bounds.top) return false;
    const LONG sourceWidth = std::clamp<LONG>(bounds.right - bounds.left, 1, 1920);
    const LONG sourceHeight = std::clamp<LONG>(bounds.bottom - bounds.top, 1, 1080);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = sourceWidth;
    info.bmiHeader.biHeight = -sourceHeight;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* pixels = nullptr;
    HDC source = CreateCompatibleDC(nullptr);
    if (!source) return false;
    HBITMAP bitmap = CreateDIBSection(source, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    if (!bitmap || !pixels) { if (bitmap) DeleteObject(bitmap); DeleteDC(source); return false; }
    HGDIOBJ previous = SelectObject(source, bitmap);
    const BOOL printed = PrintWindow(window, source, PW_RENDERFULLCONTENT);
    bool empty = true;
    const auto* bytes = static_cast<const BYTE*>(pixels);
    const size_t count = static_cast<size_t>(sourceWidth) * sourceHeight * 4;
    for (size_t offset = 0; printed && offset < count; offset += 4096) {
        if (bytes[offset] || bytes[offset + 1] || bytes[offset + 2]) { empty = false; break; }
    }
    bool captured = false;
    if (printed && !empty) {
        SetStretchBltMode(destination, HALFTONE);
        captured = StretchBlt(destination, 0, 0, width, height, source, 0, 0,
            sourceWidth, sourceHeight, SRCCOPY) != FALSE;
    } else {
        HDC desktop = GetDC(nullptr);
        if (desktop) {
            SetStretchBltMode(destination, HALFTONE);
            captured = StretchBlt(destination, 0, 0, width, height, desktop,
                bounds.left, bounds.top, bounds.right - bounds.left, bounds.bottom - bounds.top,
                SRCCOPY | CAPTUREBLT) != FALSE;
            ReleaseDC(nullptr, desktop);
        }
    }
    SelectObject(source, previous);
    DeleteObject(bitmap);
    DeleteDC(source);
    return captured;
}

constexpr UINT kMaxCaptureWidth = 1920;
constexpr UINT kMaxCaptureHeight = 1080;
constexpr uint64_t kMaxCapturePixels = 8ull * 1024 * 1024;
constexpr UINT kLiveInputWidth = 1280;
constexpr UINT kLiveInputHeight = 720;
constexpr UINT kLiveInputFrameRate = 30;

HRESULT CreateReader(SourceCapture::Kind kind, const std::filesystem::path& path,
                     ComPtr<IMFSourceReader>& reader, ComPtr<IMFMediaSource>& source,
                     const std::wstring& webcamDevice) {
    if (kind == SourceCapture::Kind::Video) {
        ComPtr<IMFAttributes> readerAttributes;
        HRESULT hr = MFCreateAttributes(&readerAttributes, 1);
        if (FAILED(hr)) return hr;
        if (FAILED(hr = readerAttributes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE))) return hr;
        return MFCreateSourceReaderFromURL(path.c_str(), readerAttributes.Get(), &reader);
    }

    ComPtr<IMFAttributes> attributes;
    HRESULT hr = MFCreateAttributes(&attributes, 1);
    if (FAILED(hr)) return hr;
    hr = attributes->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
        MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
    if (FAILED(hr)) return hr;
    IMFActivate** devices = nullptr;
    UINT32 count = 0;
    hr = MFEnumDeviceSources(attributes.Get(), &devices, &count);
    if (FAILED(hr)) return hr;
    if (!count) {
        CoTaskMemFree(devices);
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    ComPtr<IMFActivate> chosen;
    if (kind == SourceCapture::Kind::Webcam) {
        for (UINT32 i = 0; i < count; ++i) {
                WCHAR* name = nullptr;
            UINT32 length = 0;
            WCHAR* link = nullptr;
            UINT32 linkLength = 0;
            const HRESULT nameHr = devices[i]->GetAllocatedString(MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME, &name, &length);
            const HRESULT linkHr = devices[i]->GetAllocatedString(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK,
                &link, &linkLength);
            const bool isFennVirtual = SUCCEEDED(nameHr) && _wcsicmp(name, L"Fenn Virtual Camera") == 0;
            const bool matches = webcamDevice.empty() || (SUCCEEDED(linkHr) && webcamDevice == link);
            if (name) CoTaskMemFree(name);
            if (link) CoTaskMemFree(link);
            if (!isFennVirtual && matches) { chosen = devices[i]; break; }
        }
    }
    if (kind == SourceCapture::Kind::Video) chosen = nullptr;
    if (kind == SourceCapture::Kind::Webcam && !chosen) {
        for (UINT32 i = 0; i < count; ++i) devices[i]->Release();
        CoTaskMemFree(devices);
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    hr = chosen->ActivateObject(IID_PPV_ARGS(&source));
    for (UINT32 i = 0; i < count; ++i) devices[i]->Release();
    CoTaskMemFree(devices);
    if (FAILED(hr)) return hr;
    ComPtr<IMFAttributes> readerAttributes;
    hr = MFCreateAttributes(&readerAttributes, 1);
    if (FAILED(hr)) return hr;
    if (FAILED(hr = readerAttributes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE))) return hr;
    return MFCreateSourceReaderFromMediaSource(source.Get(), readerAttributes.Get(), &reader);
}

HRESULT ConfigureReader(IMFSourceReader* reader, SourceCapture::Kind kind, UINT& width, UINT& height) {
    HRESULT hr = reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE);
    if (FAILED(hr)) return hr;
    hr = reader->SetStreamSelection(MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);
    if (FAILED(hr)) return hr;
    ComPtr<IMFMediaType> type;
    hr = MFCreateMediaType(&type);
    if (FAILED(hr)) return hr;
    if (FAILED(hr = type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video))) return hr;
    if (FAILED(hr = type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32))) return hr;
    if (FAILED(hr = MFSetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, kLiveInputWidth, kLiveInputHeight))) return hr;
    if (kind == SourceCapture::Kind::Webcam &&
        FAILED(hr = MFSetAttributeRatio(type.Get(), MF_MT_FRAME_RATE, kLiveInputFrameRate, 1))) return hr;
    if (FAILED(hr = type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive))) return hr;
    hr = reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, type.Get());
    if (FAILED(hr)) return hr;
    ComPtr<IMFMediaType> actual;
    if (FAILED(hr = reader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, &actual))) return hr;
    if (FAILED(hr = MFGetAttributeSize(actual.Get(), MF_MT_FRAME_SIZE, &width, &height))) return hr;
    const uint64_t pixels = static_cast<uint64_t>(width) * height;
    if (!width || !height || pixels > kMaxCapturePixels) return MF_E_INVALIDMEDIATYPE;
    return S_OK;
}

bool ReadRgba(IMFSample* sample, UINT width, UINT height, std::vector<BYTE>& pixels) {
    if (!sample) return false;
    ComPtr<IMFMediaBuffer> buffer;
    if (FAILED(sample->ConvertToContiguousBuffer(&buffer))) return false;
    BYTE* scanline = nullptr;
    LONG stride = 0;
    ComPtr<IMF2DBuffer> buffer2d;
    if (SUCCEEDED(buffer.As(&buffer2d)) && SUCCEEDED(buffer2d->Lock2D(&scanline, &stride))) {
        pixels.resize(static_cast<size_t>(width) * height * 4);
        for (UINT y = 0; y < height; ++y) {
            const BYTE* src = scanline + static_cast<ptrdiff_t>(y) * stride;
            BYTE* dst = pixels.data() + static_cast<size_t>(y) * width * 4;
            for (UINT x = 0; x < width; ++x) {
                dst[x * 4] = src[x * 4 + 2];
                dst[x * 4 + 1] = src[x * 4 + 1];
                dst[x * 4 + 2] = src[x * 4];
                dst[x * 4 + 3] = 255;
            }
        }
        buffer2d->Unlock2D();
        return true;
    }

    BYTE* data = nullptr;
    DWORD maxLength = 0, currentLength = 0;
    if (FAILED(buffer->Lock(&data, &maxLength, &currentLength))) return false;
    const size_t expected = static_cast<size_t>(width) * height * 4;
    if (currentLength < expected) {
        buffer->Unlock();
        return false;
    }
    pixels.resize(expected);
    for (size_t i = 0; i < expected; i += 4) {
        pixels[i] = data[i + 2]; pixels[i + 1] = data[i + 1];
        pixels[i + 2] = data[i]; pixels[i + 3] = 255;
    }
    buffer->Unlock();
    return true;
}
}

SourceCapture::SourceCapture(Kind kind, std::filesystem::path path, std::wstring windowTitle,
                             std::string sourceId, std::wstring webcamDevice)
    : m_kind(kind), m_path(std::move(path)), m_windowTitle(std::move(windowTitle)),
      m_sourceId(std::move(sourceId)), m_webcamDevice(std::move(webcamDevice)),
      m_thread(&SourceCapture::Run, this) {}

std::vector<SourceCapture::WebcamDevice> SourceCapture::EnumerateWebcams() {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool uninitializeCom = SUCCEEDED(com);
    std::vector<WebcamDevice> result;
    if (FAILED(com) && com != RPC_E_CHANGED_MODE) return result;
    if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) {
        if (uninitializeCom) CoUninitialize();
        return result;
    }
    ComPtr<IMFAttributes> attributes;
    IMFActivate** devices = nullptr;
    UINT32 count = 0;
    if (SUCCEEDED(MFCreateAttributes(&attributes, 1)) &&
        SUCCEEDED(attributes->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
            MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID)) &&
        SUCCEEDED(MFEnumDeviceSources(attributes.Get(), &devices, &count))) {
        for (UINT32 i = 0; i < count; ++i) {
            WCHAR* name = nullptr;
            WCHAR* link = nullptr;
            UINT32 nameLength = 0, linkLength = 0;
            const HRESULT nameHr = devices[i]->GetAllocatedString(MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME, &name, &nameLength);
            const HRESULT linkHr = devices[i]->GetAllocatedString(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK,
                &link, &linkLength);
            if (SUCCEEDED(nameHr) && SUCCEEDED(linkHr) && _wcsicmp(name, L"Fenn Virtual Camera") != 0)
                result.emplace_back(name, link);
            if (name) CoTaskMemFree(name);
            if (link) CoTaskMemFree(link);
            devices[i]->Release();
        }
        CoTaskMemFree(devices);
    }
    MFShutdown();
    if (uninitializeCom) CoUninitialize();
    return result;
}

SourceCapture::~SourceCapture() {
    m_stopping.store(true);
    if (m_thread.joinable()) m_thread.join();
}

void SourceCapture::Publish(std::vector<BYTE>&& pixels, UINT width, UINT height) {
    auto frame = std::make_shared<Frame>();
    frame->rgba = std::move(pixels);
    frame->width = width;
    frame->height = height;
    std::lock_guard lock(m_frameMutex);
    m_frame = std::move(frame);
}

std::shared_ptr<const SourceCapture::Frame> SourceCapture::LatestFrame() {
    std::lock_guard lock(m_frameMutex);
    return m_frame;
}

void SourceCapture::Run() {
    if (m_kind == Kind::Pipe) RunPipe();
    else if (m_kind == Kind::Screen || m_kind == Kind::Window) RunDesktopCapture();
    else {
        // A camera can be temporarily busy while an editor/client releases it.
        // Keep the explicitly requested capture alive and reconnect after failure.
        while (!m_stopping.load()) {
            RunMediaFoundation();
            for (int delay = 0; delay < 10 && !m_stopping.load(); ++delay)
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
}

void SourceCapture::RunPipe() {
    const std::wstring pipeName = L"\\\\.\\pipe\\FennVirtualCameraCapture-" +
        std::wstring(m_sourceId.begin(), m_sourceId.end());
    struct Header { UINT32 magic; UINT32 width; UINT32 height; UINT32 bytes; };
    constexpr UINT32 magic = 0x46564D46;
    auto read_exact = [](HANDLE pipe, BYTE* destination, DWORD length) {
        DWORD offset = 0;
        while (offset < length) {
            DWORD read = 0;
            if (!ReadFile(pipe, destination + offset, length - offset, &read, nullptr) || !read) return false;
            offset += read;
        }
        return true;
    };
    while (!m_stopping.load()) {
        HANDLE pipe = CreateFileW(pipeName.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL, nullptr);
        if (pipe == INVALID_HANDLE_VALUE) {
            if (GetLastError() == ERROR_PIPE_BUSY) WaitNamedPipeW(pipeName.c_str(), 500);
            else std::this_thread::sleep_for(std::chrono::milliseconds(250));
            continue;
        }
        while (!m_stopping.load()) {
            Header header{};
            if (!read_exact(pipe, reinterpret_cast<BYTE*>(&header), sizeof(header)) ||
                header.magic != magic || !header.width || !header.height ||
                static_cast<uint64_t>(header.width) * header.height > kMaxCapturePixels ||
                header.bytes != static_cast<uint64_t>(header.width) * header.height * 4) break;
            std::vector<BYTE> pixels(header.bytes);
            if (!read_exact(pipe, pixels.data(), header.bytes)) break;
            Publish(std::move(pixels), header.width, header.height);
        }
        CloseHandle(pipe);
    }
}

void SourceCapture::RunMediaFoundation() {
    const HRESULT apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool uninitializeCom = SUCCEEDED(apartment);
    if (FAILED(apartment) && apartment != RPC_E_CHANGED_MODE) return;
    if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) {
        if (uninitializeCom) CoUninitialize();
        return;
    }
    ComPtr<IMFMediaSource> source;
    ComPtr<IMFSourceReader> reader;
    UINT width = 0, height = 0;
    if (SUCCEEDED(CreateReader(m_kind, m_path, reader, source, m_webcamDevice)) &&
        SUCCEEDED(ConfigureReader(reader.Get(), m_kind, width, height))) {
        LONGLONG firstTimestamp = -1;
        auto firstWallTime = std::chrono::steady_clock::now();
        while (!m_stopping.load()) {
            DWORD flags = 0, stream = 0;
            LONGLONG timestamp = 0;
            ComPtr<IMFSample> sample;
            const HRESULT hr = reader->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0,
                &stream, &flags, &timestamp, &sample);
            if (FAILED(hr)) break;
            if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
                firstTimestamp = -1;
                PROPVARIANT position;
                PropVariantInit(&position);
                position.vt = VT_I8;
                position.hVal.QuadPart = 0;
                if (FAILED(reader->SetCurrentPosition(GUID_NULL, position))) break;
                continue;
            }
            if (sample) {
                if (m_kind == Kind::Video && timestamp >= 0) {
                    if (firstTimestamp < 0 || timestamp < firstTimestamp) {
                        firstTimestamp = timestamp;
                        firstWallTime = std::chrono::steady_clock::now();
                    } else {
                        const auto due = firstWallTime + std::chrono::nanoseconds((timestamp - firstTimestamp) * 100);
                        std::this_thread::sleep_until(due);
                    }
                }
                std::vector<BYTE> pixels;
                if (ReadRgba(sample.Get(), width, height, pixels)) Publish(std::move(pixels), width, height);
            }
        }
    }
    reader.Reset();
    if (source) source->Shutdown();
    source.Reset();
    MFShutdown();
    if (uninitializeCom) CoUninitialize();
}

void SourceCapture::RunDesktopCapture() {
    const UINT width = kMaxCaptureWidth, height = kMaxCaptureHeight;
    HDC memory = CreateCompatibleDC(nullptr);
    if (!memory) return;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = static_cast<LONG>(width);
    info.bmiHeader.biHeight = -static_cast<LONG>(height);
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bitmapPixels = nullptr;
    HBITMAP bitmap = CreateDIBSection(memory, &info, DIB_RGB_COLORS, &bitmapPixels, nullptr, 0);
    if (!bitmap || !bitmapPixels) { if (bitmap) DeleteObject(bitmap); DeleteDC(memory); return; }
    HGDIOBJ previous = SelectObject(memory, bitmap);
    while (!m_stopping.load()) {
        bool captured = false;
        if (m_kind == Kind::Screen) {
            HDC desktop = GetDC(nullptr);
            if (desktop) {
                const int left = GetSystemMetrics(SM_XVIRTUALSCREEN);
                const int top = GetSystemMetrics(SM_YVIRTUALSCREEN);
                const int sw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
                const int sh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
                captured = sw > 0 && sh > 0 && StretchBlt(memory, 0, 0, width, height,
                    desktop, left, top, sw, sh, SRCCOPY | CAPTUREBLT) != FALSE;
                ReleaseDC(nullptr, desktop);
            }
        } else {
            HWND window = find_capture_window(m_windowTitle);
            if (window) captured = capture_window(window, memory, width, height);
        }
        if (captured) {
            std::vector<BYTE> pixels(static_cast<size_t>(width) * height * 4);
            const auto* source = static_cast<const BYTE*>(bitmapPixels);
            for (size_t i = 0; i < pixels.size(); i += 4) {
                pixels[i] = source[i + 2]; pixels[i + 1] = source[i + 1];
                pixels[i + 2] = source[i]; pixels[i + 3] = 255;
            }
            Publish(std::move(pixels), width, height);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(33));
    }
    SelectObject(memory, previous);
    DeleteObject(bitmap);
    DeleteDC(memory);
}
