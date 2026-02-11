// ReSharper disable CppDFAConstantParameter
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <ClibUtil/simpleINI.hpp>

#include "REX/REX/Singleton.h"

namespace shadow::config
{
    class Settings : public REX::Singleton<Settings>
    {
    public:
        static constexpr std::uint32_t defaultDuration = 3;
        static constexpr auto pluginName = "ShadowOpportunist.esp";
        static constexpr auto pluginNamePerk = "ShadowOpportunist_Perk.esp";
        static constexpr std::uint32_t defaultRequiredPerkID = 0x800;
        static constexpr auto mcmModNamePrimary = "ShadowOpportunistMCM";

        void Load();
        void LogEnvironmentAndConfigPath() const;

        bool debugLogging{ false };
        bool logDecisionDetails{ false };
        std::uint32_t decisionLogInterval{ 200 };
        bool triggerOnSpotted{ false };
        bool enableEffectFeedback{ true };
        std::uint32_t duration{ defaultDuration };
        bool enableSlowTimeImmunity{ true };
        bool requirePerk{ false };
        bool requireCombat{ true };
        bool requireSneaking{ true };
        bool requireHostile{ false };
        bool requireCombatTarget{ false };
        bool requireLineOfSight{ false };
        bool rejectMarkedForDeletionActors{ false };
        std::vector<std::pair<std::string, std::uint32_t>> requiredPerks{};

    private:
        static std::filesystem::path GetMCMSettingsPath(std::string_view a_modName);
        static std::filesystem::path GetMCMConfigPath(std::string_view a_modName);
        static std::string DetectMCMModName();
        static std::filesystem::path GetIniPath();

        template <class T>
        static void GetValue(CSimpleIniA& a_ini, T& a_value, const char* a_section, const char* a_key, const char* a_comment)
        {
            clib_util::ini::get_value(a_ini, a_value, a_section, a_key, a_comment);
        }

        static void GetValue(CSimpleIniA& a_ini,
                             std::vector<std::pair<std::string, std::uint32_t>>& a_value,
                             const char* a_section,
                             const char* a_key,
                             const char* a_comment);
        static void MigrateValue(CSimpleIniA& a_ini, const char* a_from, const char* a_to, const char* a_key);
    };
}
