#pragma once
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>
#include <string>
#include <cwctype>
#include <filesystem>
#include <cstring>
#include <algorithm>
#include <cstdlib>

// A single latest frame, consumed only while the expanded Fenn page is visible.
class TilePreview {
    using MicrosoftPtr = Microsoft::WRL::ComPtr<IMFSourceReader>;
    struct State {
        std::mutex mutex;
        bool stopping = false;
        HRESULT error = S_OK;
        UINT width = 0, height = 0;
        LONG stride = 0;
        unsigned sequence = 0;
        std::vector<BYTE> pixels;
        MicrosoftPtr reader;
    };
    class Callback final : public IMFSourceReaderCallback {
        std::atomic<ULONG> references{1};
        std::shared_ptr<State> state;
    public:
        explicit Callback(std::shared_ptr<State> value) : state(std::move(value)) {}
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** output) override {
            if (!output) return E_POINTER;
            *output = nullptr;
            if (iid == IID_IUnknown || iid == __uuidof(IMFSourceReaderCallback)) {
                *output = static_cast<IMFSourceReaderCallback*>(this); AddRef(); return S_OK;
            }
            return E_NOINTERFACE;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return ++references; }
        ULONG STDMETHODCALLTYPE Release() override { const auto count = --references; if (!count) delete this; return count; }
        HRESULT STDMETHODCALLTYPE OnEvent(DWORD, IMFMediaEvent*) override { return S_OK; }
        HRESULT STDMETHODCALLTYPE OnFlush(DWORD) override { return S_OK; }
        HRESULT STDMETHODCALLTYPE OnReadSample(HRESULT status, DWORD, DWORD, LONGLONG, IMFSample* sample) override {
            Microsoft::WRL::ComPtr<IMFSourceReader> reader;
            {
                std::lock_guard lock(state->mutex);
                if (state->stopping) return S_OK;
                if (FAILED(status)) { state->error = status; return S_OK; }
            }
            if (sample) {
                Microsoft::WRL::ComPtr<IMFMediaBuffer> buffer;
                if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer))) {
                    BYTE* data = nullptr; DWORD length = 0;
                    if (SUCCEEDED(buffer->Lock(&data, nullptr, &length))) {
                        const size_t pitch = static_cast<size_t>(std::abs(state->stride));
                        if (pitch >= state->width * 4 && pitch * state->height <= length) {
                            std::vector<BYTE> pixels(static_cast<size_t>(state->width) * state->height * 4);
                            for (UINT row = 0; row < state->height; ++row) {
                                const size_t source_row = state->stride < 0 ? state->height - 1 - row : row;
                                std::memcpy(pixels.data() + static_cast<size_t>(row) * state->width * 4,
                                            data + source_row * pitch, state->width * 4);
                            }
                            std::lock_guard lock(state->mutex);
                            if (!state->stopping) { state->pixels = std::move(pixels); ++state->sequence; }
                        }
                        buffer->Unlock();
                    }
                }
            }
            // Bound the tile's consumer rate even if the source returns samples
            // faster than real time. Stop remains responsive during this wait.
            for (int delay = 0; delay < 8; ++delay) {
                { std::lock_guard lock(state->mutex); if (state->stopping) return S_OK; }
                Sleep(10);
            }
            { std::lock_guard lock(state->mutex); if (!state->stopping) reader = state->reader; }
            if (reader) {
                const auto result = reader->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, nullptr, nullptr, nullptr);
                if (FAILED(result)) { std::lock_guard lock(state->mutex); state->error = result; }
            }
            return S_OK;
        }
    };
    std::shared_ptr<State> state;
    Microsoft::WRL::ComPtr<IMFMediaSource> source;
    bool mf_started = false;
    unsigned written_sequence = 0;
    static void require(HRESULT result) { if (FAILED(result)) throw result; }
public:
    bool ready = false;
    std::string error;
    bool running() const { return state != nullptr; }
    bool start() {
        if (running()) return true;
        error.clear(); ready = false; written_sequence = 0;
        try {
            if (!mf_started) { require(MFStartup(MF_VERSION)); mf_started = true; }
            Microsoft::WRL::ComPtr<IMFAttributes> attributes;
            require(MFCreateAttributes(&attributes, 2));
            require(attributes->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID));
            IMFActivate** devices = nullptr; UINT count = 0;
            require(MFEnumDeviceSources(attributes.Get(), &devices, &count));
            Microsoft::WRL::ComPtr<IMFActivate> selected;
            unsigned matches = 0;
            for (UINT index = 0; index < count; ++index) {
                wchar_t* raw = nullptr; UINT length = 0;
                if (SUCCEEDED(devices[index]->GetAllocatedString(MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME, &raw, &length))) {
                    std::wstring name(raw, length); CoTaskMemFree(raw);
                    for (auto& character : name) character = std::towlower(character);
                    if (name == L"fenn virtual camera" || name == L"fenn virtual camera (windows virtual camera)") { selected = devices[index]; ++matches; }
                }
                devices[index]->Release();
            }
            CoTaskMemFree(devices);
            if (matches != 1) { error = "Install Fenn Virtual Camera in the editor to see its live output."; return false; }
            require(selected->ActivateObject(IID_PPV_ARGS(&source)));
            state = std::make_shared<State>();
            Microsoft::WRL::ComPtr<IMFSourceReaderCallback> callback;
            callback.Attach(new Callback(state));
            require(MFCreateAttributes(&attributes, 2));
            require(attributes->SetUnknown(MF_SOURCE_READER_ASYNC_CALLBACK, callback.Get()));
            require(attributes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE));
            MicrosoftPtr reader;
            require(MFCreateSourceReaderFromMediaSource(source.Get(), attributes.Get(), &reader));
            Microsoft::WRL::ComPtr<IMFMediaType> format;
            for (DWORD index = 0; index < 32; ++index) {
                Microsoft::WRL::ComPtr<IMFMediaType> candidate;
                if (FAILED(reader->GetNativeMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, index, &candidate))) break;
                GUID subtype{}; require(candidate->GetGUID(MF_MT_SUBTYPE, &subtype));
                if (subtype == MFVideoFormat_RGB32) { format = candidate; break; }
            }
            if (!format) {
                require(reader->GetNativeMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, &format));
                require(format->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32));
            }
            require(MFGetAttributeSize(format.Get(), MF_MT_FRAME_SIZE, &state->width, &state->height));
            if (!state->width || !state->height || state->width > 1920 || state->height > 1080) throw E_INVALIDARG;
            UINT32 stride = state->width * 4;
            format->GetUINT32(MF_MT_DEFAULT_STRIDE, &stride); state->stride = static_cast<LONG>(stride);
            require(reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, format.Get()));
            require(reader->SetStreamSelection(MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE));
            { std::lock_guard lock(state->mutex); state->reader = reader; }
            require(reader->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, nullptr, nullptr, nullptr));
            return true;
        } catch (...) { error = "Live camera preview is unavailable. Try Refresh or reopen the editor."; stop(); return false; }
    }
    bool write_frame(const std::filesystem::path& destination) {
        if (!state) return false;
        std::vector<BYTE> pixels; UINT width, height;
        {
            std::lock_guard lock(state->mutex);
            if (FAILED(state->error)) { ready = false; error = "The camera preview stopped. Press Refresh to reconnect."; return false; }
            if (state->sequence == written_sequence || state->pixels.empty()) return false;
            pixels = state->pixels; width = state->width; height = state->height; written_sequence = state->sequence;
        }
        try {
            Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
            require(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)));
            Microsoft::WRL::ComPtr<IWICBitmap> bitmap;
            require(factory->CreateBitmapFromMemory(width, height, GUID_WICPixelFormat32bppBGR, width * 4,
                static_cast<UINT>(pixels.size()), pixels.data(), &bitmap));
            Microsoft::WRL::ComPtr<IWICBitmapScaler> scaler;
            require(factory->CreateBitmapScaler(&scaler));
            const UINT scaled_width = 400, scaled_height = std::max(1U, height * scaled_width / width);
            require(scaler->Initialize(bitmap.Get(), scaled_width, scaled_height, WICBitmapInterpolationModeLinear));
            auto temporary = destination; temporary += L".tmp";
            {
                Microsoft::WRL::ComPtr<IWICStream> stream;
                require(factory->CreateStream(&stream));
                require(stream->InitializeFromFilename(temporary.c_str(), GENERIC_WRITE));
                Microsoft::WRL::ComPtr<IWICBitmapEncoder> encoder;
                require(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder));
                require(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache));
                Microsoft::WRL::ComPtr<IWICBitmapFrameEncode> frame;
                require(encoder->CreateNewFrame(&frame, nullptr)); require(frame->Initialize(nullptr));
                require(frame->SetSize(scaled_width, scaled_height));
                WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
                require(frame->SetPixelFormat(&format)); require(frame->WriteSource(scaler.Get(), nullptr));
                require(frame->Commit()); require(encoder->Commit());
            }
            if (!MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING)) throw E_FAIL;
            ready = true; return true;
        } catch (...) { error = "Could not update the tile preview image."; return false; }
    }
    void stop() {
        MicrosoftPtr reader;
        if (state) { std::lock_guard lock(state->mutex); state->stopping = true; reader = std::move(state->reader); }
        if (reader) reader->Flush(MF_SOURCE_READER_ALL_STREAMS);
        if (source) source->Shutdown();
        source.Reset(); reader.Reset(); state.reset(); ready = false;
    }
    ~TilePreview() { stop(); if (mf_started) MFShutdown(); }
};
