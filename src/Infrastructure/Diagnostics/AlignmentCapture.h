#pragma once

#include "Application/Persistence/IAtomicFileWriter.h"
#include "Application/Rendering/RenderFrame.h"
#include "Core/Catalog/Catalog.h"

#include <filesystem>

namespace StarrySkies
{
    struct AlignmentRuntimeContext
    {
        int GameYear = 0;
        int GameMonth = 0;
        int GameDay = 0;
        float GameHour = 0.0F;
        float GameDaysPassed = 0.0F;
        Vector3 PlayerPosition{};
    };

    Result<std::filesystem::path> WriteAlignmentCapture(
        const EngineFrame& frame,
        const Catalog& catalog,
        const AlignmentRuntimeContext& context,
        const std::filesystem::path& outputPath,
        IAtomicFileWriter& writer);
}
