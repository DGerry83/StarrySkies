#include <F4SE/Impl/PCH.hpp>

#include "AppConfig.h"
#include "Composition.h"

#include <F4SE/API.hpp>
#include <F4SE/Core.hpp>
#include <F4SE/PluginInfo.hpp>
#include <F4SE/PluginVersionData.hpp>
#include <F4SE/QueryInterface.hpp>
#include <F4SE/LoadInterface.hpp>
#include <F4SE/MessagingInterface.hpp>
#include <F4SE/Versions.hpp>
#include <REX/Log.hpp>

#include <string>

namespace
{
    void OnF4seMessage(F4SE::MessagingInterface::Message* message)
    {
        if (message != nullptr && message->GetType() == F4SE::MessagingInterface::MessageType::kPostPostLoad)
        {
            StarrySkies::Composition::PostPostLoad();
        }
    }
}

F4SE_PLUGIN_VERSION = []() consteval noexcept {
    F4SE::PluginVersionData data{};
    data.SetPluginName(StarrySkies::PluginName);
    data.SetPluginAuthor(StarrySkies::PluginAuthor);
    data.SetPluginVersion(REX::Version{
        StarrySkies::VersionMajor,
        StarrySkies::VersionMinor,
        StarrySkies::VersionPatch,
        StarrySkies::VersionBuild });
    data.SetUseSignatureScanning(false);
    data.SetUseAddressLibrary_RuntimeNG(false);
    data.SetUseAddressLibrary_RuntimeAE(true);
    data.SetUseNoStructs(false);
    data.SetIsLayoutDependent_RuntimeNG(false);
    data.SetIsLayoutDependent_RuntimeAE(true);
    data.SetCompatibleVersions({
        F4SE::RUNTIME_LATEST_OG,
        REL::CreateRuntime(1, 11, 240, 0),
    });
    return data;
}();

F4SE_PLUGIN_QUERY(const F4SE::QueryInterface* a_f4se, F4SE::PluginInfo* a_info)
{
    if (!a_f4se || !a_info) {
        return false;
    }

    const auto version = a_f4se->GetRuntimeVersion();
    if (version != F4SE::RUNTIME_LATEST_OG && version != REL::CreateRuntime(1, 11, 240, 0)) {
        return false;
    }

    const auto data = F4SE::PluginVersionData::GetSingleton();
    a_info->SetDataVersion(F4SE::PluginInfo::DATA_VERSION);
    a_info->SetPluginName(data->GetPluginName());
    a_info->SetPluginVersion(data->GetPluginVersion());
    return true;
}

F4SE_PLUGIN_LOAD(const F4SE::LoadInterface* a_f4se)
{
    if (!a_f4se) {
        return false;
    }

    F4SE::Init(a_f4se, { .logFileName = std::string(StarrySkies::PluginName) });
    StarrySkies::Composition::Initialize();
    F4SE::GetMessagingInterface()->RegisterListener(&OnF4seMessage);
    return true;
}
