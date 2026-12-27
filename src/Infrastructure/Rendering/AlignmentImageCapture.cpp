#include "AlignmentImageCapture.h"

#include "D3D11StarRenderer.h"

#include <wrl/client.h>

#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace
{
    StarrySkies::Error MakeError(
        StarrySkies::ErrorCode code,
        const char* message,
        const std::filesystem::path& path)
    {
        StarrySkies::Error error{};
        error.Code = code;
        error.Message = message;
        error.Path = path;
        return error;
    }

    void WriteU16(std::ofstream& stream, std::uint16_t value)
    {
        const char bytes[2] = {
            static_cast<char>(value & 0xFFu),
            static_cast<char>((value >> 8) & 0xFFu)
        };
        stream.write(bytes, 2);
    }

    void WriteU32(std::ofstream& stream, std::uint32_t value)
    {
        const char bytes[4] = {
            static_cast<char>(value & 0xFFu),
            static_cast<char>((value >> 8) & 0xFFu),
            static_cast<char>((value >> 16) & 0xFFu),
            static_cast<char>((value >> 24) & 0xFFu)
        };
        stream.write(bytes, 4);
    }

    void WriteI32(std::ofstream& stream, std::int32_t value)
    {
        WriteU32(stream, static_cast<std::uint32_t>(value));
    }
}

namespace StarrySkies
{
    Result<std::filesystem::path> CaptureStarLayerImage(
        D3D11StarRenderer& renderer,
        ID3D11Device* device,
        ID3D11DeviceContext* context,
        const Catalog& catalog,
        const RenderSettings& settings,
        const EngineFrame& frame,
        const std::filesystem::path& outputPath)
    {
        if (device == nullptr || context == nullptr || frame.Targets.Width == 0 || frame.Targets.Height == 0)
        {
            return Result<std::filesystem::path>::Failure(
                MakeError(ErrorCode::InvalidArgument, "Star-layer capture requires a device and valid dimensions", outputPath));
        }

        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = frame.Targets.Width;
        desc.Height = frame.Targets.Height;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET;
        HRESULT hr = device->CreateTexture2D(&desc, nullptr, texture.GetAddressOf());
        if (FAILED(hr))
        {
            return Result<std::filesystem::path>::Failure(
                MakeError(ErrorCode::Unknown, "Failed to create star-layer render target", outputPath));
        }

        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
        hr = device->CreateRenderTargetView(texture.Get(), nullptr, rtv.GetAddressOf());
        if (FAILED(hr))
        {
            return Result<std::filesystem::path>::Failure(
                MakeError(ErrorCode::Unknown, "Failed to create star-layer RTV", outputPath));
        }

        desc.BindFlags = 0;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> staging;
        hr = device->CreateTexture2D(&desc, nullptr, staging.GetAddressOf());
        if (FAILED(hr))
        {
            return Result<std::filesystem::path>::Failure(
                MakeError(ErrorCode::Unknown, "Failed to create star-layer readback target", outputPath));
        }

        const float clear[4] = { 0.0F, 0.0F, 0.0F, 0.0F };
        context->ClearRenderTargetView(rtv.Get(), clear);
        EngineFrame captureFrame = frame;
        captureFrame.Targets.SceneColorRtv = rtv.Get();
        const auto rendered = renderer.Render(catalog, settings, captureFrame);
        if (rendered.HasError())
        {
            return Result<std::filesystem::path>::Failure(rendered.Error());
        }

        context->CopyResource(staging.Get(), texture.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        hr = context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped);
        if (FAILED(hr) || mapped.pData == nullptr)
        {
            return Result<std::filesystem::path>::Failure(
                MakeError(ErrorCode::Unknown, "Failed to map star-layer readback", outputPath));
        }

        std::ofstream output(outputPath, std::ios::binary | std::ios::trunc);
        if (!output)
        {
            context->Unmap(staging.Get(), 0);
            return Result<std::filesystem::path>::Failure(
                MakeError(ErrorCode::WriteFailed, "Failed to open star-layer BMP for writing", outputPath));
        }

        const std::uint32_t rowBytes = frame.Targets.Width * 4U;
        const std::uint32_t imageBytes = rowBytes * frame.Targets.Height;
        output.put('B');
        output.put('M');
        WriteU32(output, 54U + imageBytes);
        WriteU16(output, 0);
        WriteU16(output, 0);
        WriteU32(output, 54U);
        WriteU32(output, 40U);
        WriteI32(output, static_cast<std::int32_t>(frame.Targets.Width));
        WriteI32(output, -static_cast<std::int32_t>(frame.Targets.Height));
        WriteU16(output, 1);
        WriteU16(output, 32);
        WriteU32(output, 0);
        WriteU32(output, imageBytes);
        WriteI32(output, 2835);
        WriteI32(output, 2835);
        WriteU32(output, 0);
        WriteU32(output, 0);

        for (std::uint32_t y = 0; y < frame.Targets.Height; ++y)
        {
            const auto* row = static_cast<const std::byte*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch;
            output.write(reinterpret_cast<const char*>(row), rowBytes);
        }
        context->Unmap(staging.Get(), 0);
        if (!output)
        {
            return Result<std::filesystem::path>::Failure(
                MakeError(ErrorCode::WriteFailed, "Failed to write star-layer BMP", outputPath));
        }
        return Result<std::filesystem::path>::Success(outputPath);
    }
}
