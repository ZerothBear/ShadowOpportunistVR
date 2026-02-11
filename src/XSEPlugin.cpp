#include "PCH.h"

#include "bootstrap/PluginBootstrap.h"

SKSEPluginInfo(
        .Version = Plugin::VERSION,
        .Name = Plugin::NAME.data(),
        .Author = "GabonZ",
        .StructCompatibility = SKSE::StructCompatibility::Independent,
        .RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary);

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
#ifdef WAIT_FOR_DEBUGGER
    while (!IsDebuggerPresent()) {
        Sleep(1000);
    }
#endif

    return shadow::bootstrap::Initialize(a_skse);
}
