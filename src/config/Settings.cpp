#include "PCH.h"

#include "config/Settings.h"

#include <array>
#include <cstdlib>
#include <format>

namespace shadow::config
{
    void Settings::Load()
    {
        const auto path = GetIniPath();
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) {
            logger::warn("Failed to create config directory {}: {}", path.parent_path().string(), ec.message());
        }

        CSimpleIniA ini;
        ini.SetUnicode();
        ini.LoadFile(path.string().c_str());

        MigrateValue(ini, "General", "Debug", "bDebugLogging");
        MigrateValue(ini, "General", "Debug", "bLogDecisionDetails");
        MigrateValue(ini, "General", "Debug", "iDecisionLogEvery");
        MigrateValue(ini, "General", "Conditions", "bTriggerOnSpotted");
        MigrateValue(ini, "General", "Conditions", "bRequireCombat");
        MigrateValue(ini, "General", "Conditions", "bRequireSneaking");
        MigrateValue(ini, "General", "Conditions", "bRequireHostile");
        MigrateValue(ini, "General", "Conditions", "bRequireCombatTarget");
        MigrateValue(ini, "General", "Conditions", "bRequireLineOfSight");

        GetValue(ini, debugLogging, "Debug", "bDebugLogging", "; Toggle debug logging");
        GetValue(ini, logDecisionDetails, "Debug", "bLogDecisionDetails", "; Log detailed detection decision data (debug only)");
        GetValue(ini, decisionLogInterval, "Debug", "iDecisionLogEvery", "; Decision log interval in detection calls (0 = off)");
        GetValue(ini, triggerOnSpotted, "Conditions", "bTriggerOnSpotted", "; Trigger when spotted flag is true (ignores score threshold)");
        GetValue(ini, enableEffectFeedback, "General", "bEnableEffectFeedback", "; Toggle visuals and sound");
        GetValue(ini, duration, "General", "iDuration", "; Duration (seconds) for the effect");
        GetValue(ini, enableSlowTimeImmunity, "General", "bSlowTimePlayerImmunity", "; Toggle player immunity to the slow time effect");
        GetValue(ini, requirePerk, "General", "bRequirePerk", "; Require the Shadow Opportunist perk");
        GetValue(ini, requireCombat, "Conditions", "bRequireCombat", "; Require player to be in combat");
        GetValue(ini, requireSneaking, "Conditions", "bRequireSneaking", "; Require player to be sneaking");
        GetValue(ini, requireHostile, "Conditions", "bRequireHostile", "; Require detecting actor to be hostile to player");
        GetValue(ini, requireCombatTarget, "Conditions", "bRequireCombatTarget", "; Require detecting actor to have player as combat target");
        GetValue(ini, requireLineOfSight, "Conditions", "bRequireLineOfSight", "; Require line of sight (hasLOS) to player");
        GetValue(ini, rejectMarkedForDeletionActors, "Conditions", "bRejectMarkedForDeletionActors", "; Ignore detections from actors marked for deletion");
        GetValue(ini,
                 requiredPerks,
                 "General",
                 "sRequiredPerks",
                 "; Advanced perk override (format: plugin|formID,plugin|formID)\n; Leave empty to use the default perk when bRequirePerk = true");

        const auto saveResult = ini.SaveFile(path.string().c_str());
        if (saveResult < 0) {
            logger::error("Failed to save config to {} (err={})", path.string(), saveResult);
        }
    }

    void Settings::LogEnvironmentAndConfigPath() const
    {
        auto logEnv = [](const char* a_name) {
            if (const auto* val = std::getenv(a_name); val && *val) {
                logger::info("{}={}", a_name, val);
            } else {
                logger::info("{}=<unset>", a_name);
            }
        };

        logger::info("Config path resolution:");
        logEnv("MO2_OVERWRITE");
        logEnv("MO2_OVERWRITE_DIR");
        logEnv("MO2_OVERWRITE_PATH");
        logEnv("MO2_BASEDIR");
        logEnv("MO2_BASE_DIR");
        logEnv("MO2_ROOT");

        std::error_code ec;
        const auto primary = std::string{mcmModNamePrimary};
        const auto primarySettings = GetMCMSettingsPath(primary);
        const auto primaryConfig = GetMCMConfigPath(primary);

        logger::info("MCM settings path: {} (exists={})", primarySettings.string(), std::filesystem::exists(primarySettings, ec));
        logger::info("MCM config path: {} (exists={})", primaryConfig.string(), std::filesystem::exists(primaryConfig, ec));
        const auto resolvedMCM = DetectMCMModName();
        logger::info("Resolved MCM mod name: {}", resolvedMCM.empty() ? "<none>" : resolvedMCM);

        const auto path = GetIniPath();
        logger::info("Resolved config path: {}", path.string());
    }

    std::filesystem::path Settings::GetMCMSettingsPath(const std::string_view a_modName)
    {
        const auto iniName = std::format("{}.ini", a_modName);
        return std::filesystem::path("Data") / "MCM" / "Settings" / iniName;
    }

    std::filesystem::path Settings::GetMCMConfigPath(const std::string_view a_modName)
    {
        return std::filesystem::path("Data") / "MCM" / "Config" / a_modName / "config.json";
    }

    std::string Settings::DetectMCMModName()
    {
        std::error_code ec;
        const auto name = std::string{mcmModNamePrimary};
        if (name.empty()) {
            return {};
        }

        const auto settings = GetMCMSettingsPath(name);
        const auto config = GetMCMConfigPath(name);
        if (std::filesystem::exists(settings, ec) || std::filesystem::exists(config, ec)) {
            return name;
        }

        return {};
    }

    std::filesystem::path Settings::GetIniPath()
    {
        const auto iniName = std::format("{}.ini", Plugin::NAME);
        const auto suffix = std::filesystem::path("SKSE") / "Plugins" / iniName;

        if (const auto mcmMod = DetectMCMModName(); !mcmMod.empty()) {
            return GetMCMSettingsPath(mcmMod);
        }

        auto useEnv = [&](const char* a_env, std::filesystem::path& a_out) {
            if (!a_env || !*a_env) {
                return false;
            }
            a_out = std::filesystem::path(a_env) / suffix;
            return true;
        };

        std::filesystem::path path;
        if (useEnv(std::getenv("MO2_OVERWRITE"), path) ||
            useEnv(std::getenv("MO2_OVERWRITE_DIR"), path) ||
            useEnv(std::getenv("MO2_OVERWRITE_PATH"), path)) {
            return path;
        }

        if (const auto* base = std::getenv("MO2_BASEDIR"); base && *base) {
            return std::filesystem::path(base) / "overwrite" / suffix;
        }

        if (const auto* base = std::getenv("MO2_BASE_DIR"); base && *base) {
            return std::filesystem::path(base) / "overwrite" / suffix;
        }

        if (const auto* root = std::getenv("MO2_ROOT"); root && *root) {
            return std::filesystem::path(root) / "overwrite" / suffix;
        }

        return std::filesystem::path("Data") / suffix;
    }

    void Settings::MigrateValue(CSimpleIniA& a_ini, const char* a_from, const char* a_to, const char* a_key)
    {
        if (!a_from || !a_to || !a_key) {
            return;
        }

        if (a_ini.GetValue(a_to, a_key, nullptr)) {
            return;
        }

        if (const auto* value = a_ini.GetValue(a_from, a_key, nullptr)) {
            a_ini.SetValue(a_to, a_key, value, nullptr, true);
        }
    }

    void Settings::GetValue(CSimpleIniA& a_ini,
                            std::vector<std::pair<std::string, std::uint32_t>>& a_value,
                            const char* a_section,
                            const char* a_key,
                            const char* a_comment)
    {
        std::vector<std::string> raw;
        raw.reserve(a_value.size());
        for (auto&& [plugin, id] : a_value) {
            raw.emplace_back(std::format("{}|0x{:X}", plugin, id));
        }

        clib_util::ini::get_value(a_ini, raw, a_section, a_key, a_comment, ",");

        a_value.clear();
        for (auto&& entry : raw) {
            if (auto parsed = stl::detail::parse_plugin_form(entry)) {
                a_value.emplace_back(std::move(*parsed));
            }
        }
    }
}
