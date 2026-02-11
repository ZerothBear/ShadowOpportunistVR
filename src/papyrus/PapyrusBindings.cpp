#include "PCH.h"

#include "papyrus/PapyrusBindings.h"

#include "hooks/DetectionHooks.h"

namespace shadow::papyrus
{
    namespace
    {
        void ReloadMod(RE::StaticFunctionTag*)
        {
            hooks::ReloadSettings();
        }
    }

    bool Register(RE::BSScript::IVirtualMachine* a_vm)
    {
        a_vm->RegisterFunction("ReloadMod"sv, "ShadowOpportunistMCM"sv, ReloadMod);
        return true;
    }
}
