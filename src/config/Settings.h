// ReSharper disable CppDFAConstantParameter
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

#include <ClibUtil/simpleINI.hpp>

#include "REX/REX/Singleton.h"

namespace shadow::config
{
    class Settings : public REX::Singleton<Settings>
    {
    public:
        static constexpr std::uint32_t defaultDuration = 3;
        static constexpr std::uint32_t defaultCooldownSeconds = defaultDuration;
        static constexpr std::uint32_t defaultSlowTimePercent = 20;
        static constexpr std::uint32_t minSlowTimePercent = 10;
        static constexpr std::uint32_t maxSlowTimePercent = 100;
        // Plugin-local FormIDs for ShadowOpportunist_Perk.esp (ESL/light plugin)
        static constexpr std::uint32_t defaultOpportunistPerkID = 0x0800;
        static constexpr std::uint32_t defaultVanisherPerkID = 0x0801;
        static constexpr float defaultAmbushMaxDot = 0.0F;
        static constexpr float minAmbushMaxDot = 0.0F;
        static constexpr float maxAmbushMaxDot = 0.2F;
        static constexpr auto pluginName = "ShadowOpportunist.esp";
        static constexpr auto pluginNamePerk = "ShadowOpportunist_Perk.esp";

        static std::filesystem::path GetIniPath();
        void Load();
        void LogEnvironmentAndConfigPath() const;

        bool debugLogging{ false };
        bool logDecisionDetails{ false };
        std::uint32_t decisionLogInterval{ 200 };
        bool triggerOnSpotted{ false };
        bool enableShadowOpportunist{ true };
        bool enableShadowVanisher{ true };
        bool enableEffectFeedback{ true };
        std::uint32_t duration{ defaultDuration };
        std::uint32_t cooldownSeconds{ defaultCooldownSeconds };
        std::uint32_t combatEndGraceMs{ 5000 };
        std::uint32_t globalMinGapMs{ 1200 };
        std::uint32_t familyCooldownMs{ 25000 };
        std::uint32_t slowTimePercent{ defaultSlowTimePercent };
        bool requireOpportunistPerk{ false };
        bool requireVanisherPerk{ false };
        bool requireCombat{ true };
        bool requireSneaking{ true };
        bool requireHostile{ false };
        bool requireCombatTarget{ false };
        bool requireLineOfSight{ false };
        bool rejectMarkedForDeletionActors{ false };
        bool strictRejectDead{ true };
        bool ambushRequireFlankGate{ true };
        float ambushMaxDot{ defaultAmbushMaxDot };

    private:
        template <class T>
        static void GetValue(CSimpleIniA& a_ini, T& a_value, const char* a_section, const char* a_key, const char* a_comment)
        {
            clib_util::ini::get_value(a_ini, a_value, a_section, a_key, a_comment);
        }
        static void MigrateValue(CSimpleIniA& a_ini, const char* a_from, const char* a_to, const char* a_key);
    };
}
