// Enumerates bundled-DLL formats without reading frames or changing registration.
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <iostream>
using Microsoft::WRL::ComPtr;
void require(HRESULT hr) { if (FAILED(hr)) throw hr; }
int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return 2;
    try {
        require(CoInitializeEx(nullptr, COINIT_MULTITHREADED)); require(MFStartup(MF_VERSION));
        auto module = LoadLibraryW(argv[1]); if (!module) throw HRESULT_FROM_WIN32(GetLastError());
        auto get_class = reinterpret_cast<HRESULT(STDAPICALLTYPE*)(REFCLSID, REFIID, void**)>(GetProcAddress(module, "DllGetClassObject"));
        if (!get_class) throw E_NOINTERFACE;
        CLSID id{}; require(CLSIDFromString(L"{7B89B92E-FE71-42D0-8A41-E137D06EA184}", &id));
        unsigned formats = 0;
        {
            ComPtr<IClassFactory> factory; require(get_class(id, IID_PPV_ARGS(&factory)));
            ComPtr<IMFActivate> activation; require(factory->CreateInstance(nullptr, IID_PPV_ARGS(&activation)));
            ComPtr<IMFMediaSource> source; require(activation->ActivateObject(IID_PPV_ARGS(&source)));
            ComPtr<IMFSourceReader> reader; require(MFCreateSourceReaderFromMediaSource(source.Get(), nullptr, &reader));
            for (DWORD index = 0; index < 16; ++index) {
                ComPtr<IMFMediaType> type;
                if (FAILED(reader->GetNativeMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, index, &type))) break;
                UINT width = 0, height = 0, numerator = 0, denominator = 0; GUID subtype{};
                require(MFGetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, &width, &height));
                require(MFGetAttributeRatio(type.Get(), MF_MT_FRAME_RATE, &numerator, &denominator));
                require(type->GetGUID(MF_MT_SUBTYPE, &subtype));
                std::cout << (subtype == MFVideoFormat_RGB32 ? "RGB32" : subtype == MFVideoFormat_NV12 ? "NV12" : "other")
                          << ' ' << width << 'x' << height << ' ' << numerator << '/' << denominator << " fps\n";
                ++formats;
            }
            reader.Reset(); require(source->Shutdown()); source.Reset();
            activation->ShutdownObject(); activation->DetachObject();
        }
        MFShutdown(); CoUninitialize(); return formats ? 0 : 3;
    } catch (HRESULT hr) { std::cerr << "Format query failed: 0x" << std::hex << static_cast<unsigned>(hr) << '\n'; return 1; }
}
