#include <F4SE/Impl/PCH.hpp>

#include "AlignmentRuntime.h"

#include <RE/C/Calendar.hpp>
#include <RE/P/PlayerCharacter.hpp>

namespace StarrySkies
{
    AlignmentRuntimeContext ReadAlignmentRuntimeContext()
    {
        AlignmentRuntimeContext context{};
        if (const auto* calendar = RE::Calendar::GetSingleton())
        {
            context.GameYear = static_cast<int>(calendar->GetYear());
            context.GameMonth = static_cast<unsigned int>(calendar->GetMonth());
            context.GameDay = static_cast<unsigned int>(calendar->GetDay());
            context.GameHour = static_cast<float>(calendar->GetHour().count());
            context.GameDaysPassed = static_cast<float>(calendar->GetDaysPassed().count());
        }
        if (const auto* player = RE::PlayerCharacter::GetSingleton())
        {
            const auto position = player->GetPosition();
            context.PlayerPosition = Vector3{ position.x, position.y, position.z };
        }
        return context;
    }
}
