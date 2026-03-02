#include "PCH.h"

#include "papyrus/PapyrusBindings.h"

#include "config/Settings.h"
#include "hooks/DetectionHooks.h"

namespace shadow::papyrus
{
    namespace
    {
        template <class T>
        T GetIniValue(const RE::BSFixedString& a_section, const RE::BSFixedString& a_key, T a_defaultValue)
        {
            const auto path = config::Settings::GetIniPath();

            CSimpleIniA ini;
            ini.SetUnicode();
            if (ini.LoadFile(path.string().c_str()) < 0) {
                return a_defaultValue;
            }

            clib_util::ini::get_value(ini, a_defaultValue, a_section.c_str(), a_key.c_str(), nullptr);
            return a_defaultValue;
        }

        template <class T>
        void SetIniValue(const RE::BSFixedString& a_section, const RE::BSFixedString& a_key, T a_value)
        {
            const auto path = config::Settings::GetIniPath();

            std::error_code ec;
            std::filesystem::create_directories(path.parent_path(), ec);

            CSimpleIniA ini;
            ini.SetUnicode();
            ini.LoadFile(path.string().c_str());

            const auto value = std::to_string(a_value);
            ini.SetValue(a_section.c_str(), a_key.c_str(), value.c_str(), nullptr, true);
            ini.SaveFile(path.string().c_str());
        }

        bool GetIniBool([[maybe_unused]] RE::TESQuest* a_self, RE::BSFixedString a_section, RE::BSFixedString a_key, bool a_defaultValue)
        {
            return GetIniValue(a_section, a_key, a_defaultValue);
        }

        std::int32_t GetIniInt([[maybe_unused]] RE::TESQuest* a_self, RE::BSFixedString a_section, RE::BSFixedString a_key, std::int32_t a_defaultValue)
        {
            return GetIniValue(a_section, a_key, a_defaultValue);
        }

        float GetIniFloat([[maybe_unused]] RE::TESQuest* a_self, RE::BSFixedString a_section, RE::BSFixedString a_key, float a_defaultValue)
        {
            return GetIniValue(a_section, a_key, a_defaultValue);
        }

        void SetIniBool([[maybe_unused]] RE::TESQuest* a_self, RE::BSFixedString a_section, RE::BSFixedString a_key, bool a_value)
        {
            SetIniValue(a_section, a_key, a_value ? 1 : 0);
        }

        void SetIniInt([[maybe_unused]] RE::TESQuest* a_self, RE::BSFixedString a_section, RE::BSFixedString a_key, std::int32_t a_value)
        {
            SetIniValue(a_section, a_key, a_value);
        }

        void SetIniFloat([[maybe_unused]] RE::TESQuest* a_self, RE::BSFixedString a_section, RE::BSFixedString a_key, float a_value)
        {
            SetIniValue(a_section, a_key, a_value);
        }

        void ReloadMod([[maybe_unused]] RE::TESQuest* a_self)
        {
            hooks::ReloadSettings();
        }
    }

    bool Register(RE::BSScript::IVirtualMachine* a_vm)
    {
        a_vm->RegisterFunction("GetIniBool"sv, "ShadowOpportunistMCM"sv, GetIniBool);
        a_vm->RegisterFunction("GetIniInt"sv, "ShadowOpportunistMCM"sv, GetIniInt);
        a_vm->RegisterFunction("GetIniFloat"sv, "ShadowOpportunistMCM"sv, GetIniFloat);
        a_vm->RegisterFunction("SetIniBool"sv, "ShadowOpportunistMCM"sv, SetIniBool);
        a_vm->RegisterFunction("SetIniInt"sv, "ShadowOpportunistMCM"sv, SetIniInt);
        a_vm->RegisterFunction("SetIniFloat"sv, "ShadowOpportunistMCM"sv, SetIniFloat);
        a_vm->RegisterFunction("ReloadMod"sv, "ShadowOpportunistMCM"sv, ReloadMod);
        return true;
    }
}
