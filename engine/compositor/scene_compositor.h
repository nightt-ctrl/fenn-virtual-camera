#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include <chrono>
#include <filesystem>
#include <mutex>
#include <memory>
#include <string>
#include <vector>
#include "source_capture.h"

class SceneCompositor {
public:
    HRESULT Initialize(UINT width, UINT height);
    HRESULT Render(BYTE* destination, DWORD length, LONG pitch);

private:
    struct Layer {
        bool visible = true;
        bool text = false;
        bool dynamic = false;
        std::filesystem::path imagePath;
        std::wstring windowTitle;
        std::shared_ptr<SourceCapture> capture;
        std::shared_ptr<const SourceCapture::Frame> uploadedFrame;
        std::string textContent;
        float fontSize = 64.0f;
        float color[4]{1, 1, 1, 1};
        float x = 0, y = 0, width = 0, height = 0;
        float opacity = 1, rotation = 0;
        UINT pixelWidth = 0, pixelHeight = 0;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> texture;
    };

    HRESULT CreateDeviceAndPipeline();
    HRESULT ReloadScene();
    HRESULT LoadImage(Layer& layer);
    HRESULT RenderText(Layer& layer);
    HRESULT UploadTexture(Layer& layer, const BYTE* rgba, UINT width, UINT height);
    HRESULT DrawLayer(const Layer& layer);
    std::filesystem::path SceneFile() const;

    std::mutex m_mutex;
    UINT m_width = 0, m_height = 0;
    bool m_initialized = false;
    bool m_hasScene = false;
    bool m_outputStarted = false;
    std::filesystem::path m_sceneFile;
    std::filesystem::file_time_type m_lastWrite{};
    std::chrono::steady_clock::time_point m_nextRefresh{};
    std::vector<Layer> m_layers;
    Microsoft::WRL::ComPtr<ID3D11Device> m_device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_context;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixelShader;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_inputLayout;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_vertexBuffer;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_sampler;
    Microsoft::WRL::ComPtr<ID3D11BlendState> m_blend;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_targetTexture;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_targetView;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_stagingTexture;
};
