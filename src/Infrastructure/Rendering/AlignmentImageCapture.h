#pragma once

#include "Application/Persistence/Result.h"
#include "Application/Rendering/RenderFrame.h"
#include "Core/Catalog/Catalog.h"
#include "Core/Rendering/RenderSettings.h"

#include <d3d11.h>
#include <filesystem>

namespace StarrySkies
{
    class D3D11StarRenderer;

    Result<std::filesystem::path> CaptureStarLayerImage(
        D3D11StarRenderer& renderer,
        ID3D11Device* device,
        ID3D11DeviceContext* context,
        const Catalog& catalog,
        const RenderSettings& settings,
        const EngineFrame& frame,
        const std::filesystem::path& outputPath);
}
