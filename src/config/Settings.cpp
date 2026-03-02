#include "PCH.h"

#include "config/Settings.h"

#include <algorithm>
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
        MigrateValue(ini, "General", "Effects", "iDuration");
        MigrateValue(ini, "General", "Effects", "iCooldownSeconds");
        MigrateValue(ini, "General", "Effects", "iSlowTimePercent");
        MigrateValue(ini, "General", "Conditions", "bRequireSneaking");
        MigrateValue(ini, "General", "Conditions", "bAmbushRequireFlankGate");
        MigrateValue(ini, "General", "Conditions", "fAmbushMaxDot");
        MigrateValue(ini, "General", "Conditions", "bRequireHostile");
        MigrateValue(ini, "General", "Encounter", "bRequireCombat");
        MigrateValue(ini, "General", "Encounter", "bRequireCombatTarget");
        MigrateValue(ini, "General", "Encounter", "bRequireLineOfSight");
        MigrateValue(ini, "General", "Encounter", "bRejectMarkedForDeletionActors");
        MigrateValue(ini, "General", "Encounter", "bStrictRejectDead");
        MigrateValue(ini, "General", "Encounter", "bTriggerOnSpotted");
        MigrateValue(ini, "Conditions", "Encounter", "bRequireCombat");
        MigrateValue(ini, "Conditions", "Encounter", "bRequireCombatTarget");
        MigrateValue(ini, "Conditions", "Encounter", "bRequireLineOfSight");
        MigrateValue(ini, "Conditions", "Encounter", "bRejectMarkedForDeletionActors");
        MigrateValue(ini, "Conditions", "Encounter", "bStrictRejectDead");
        MigrateValue(ini, "Conditions", "Encounter", "bTriggerOnSpotted");
        MigrateValue(ini, "Encounter", "Conditions", "bRequireHostile");
        MigrateValue(ini, "Debug", "Reload", "bReloadNow");

        if (ini.GetValue("Conditions", "bRequireHostile", nullptr)) {
            ini.Delete("Encounter", "bRequireHostile", false);
        }
        if (ini.GetValue("Reload", "bReloadNow", nullptr)) {
            ini.Delete("Debug", "bReloadNow", false);
        }

        if (const auto* legacyRequirePerk = ini.GetValue("General", "bRequirePerk", nullptr)) {
            if (!ini.GetValue("General", "bRequireOpportunistPerk", nullptr)) {
                ini.SetValue("General", "bRequireOpportunistPerk", legacyRequirePerk, nullptr, true);
            }
            if (!ini.GetValue("General", "bRequireVanisherPerk", nullptr)) {
                ini.SetValue("General", "bRequireVanisherPerk", legacyRequirePerk, nullptr, true);
            }
        }

        GetValue(ini, enableShadowOpportunist, "General", "bEnableShadowOpportunist", "; Toggle Shadow Opportunist trigger family");
        GetValue(ini, enableShadowVanisher, "General", "bEnableShadowVanisher", "; Toggle Shadow Vanisher trigger family");
        GetValue(ini, enableEffectFeedback, "General", "bEnableEffectFeedback", "; Toggle visuals and sound");
        GetValue(ini, requireOpportunistPerk, "General", "bRequireOpportunistPerk", "; Require the Shadow Opportunist perk for SneakDetected");
        GetValue(ini, requireVanisherPerk, "General", "bRequireVanisherPerk", "; Require the Shadow Vanisher perk for AmbushHit");

        GetValue(ini, duration, "Effects", "iDuration", "; Duration (seconds) for the effect");
        cooldownSeconds = duration;  // backward-compatible default for older INI files
        GetValue(ini, cooldownSeconds, "Effects", "iCooldownSeconds", "; Cooldown (seconds) after trigger before it can trigger again");
        GetValue(ini, slowTimePercent, "Effects", "iSlowTimePercent", "; Slow-time scale percentage (100 = normal time, 20 = original mod behavior)");
        slowTimePercent = std::clamp(
            slowTimePercent,
            Settings::minSlowTimePercent,
            Settings::maxSlowTimePercent);

        GetValue(ini, requireSneaking, "Conditions", "bRequireSneaking", "; Require player to be sneaking");
        GetValue(ini, ambushRequireFlankGate, "Conditions", "bAmbushRequireFlankGate", "; Require ambush attacker to be side/back of player");
        GetValue(ini, ambushMaxDot, "Conditions", "fAmbushMaxDot", "; Front-hemisphere dot threshold for ambush gate (0.0=90deg, 0.2=~78deg)");
        GetValue(ini, requireHostile, "Conditions", "bRequireHostile", "; Require detecting actor to be hostile to player");
        ambushMaxDot = std::clamp(
            ambushMaxDot,
            Settings::minAmbushMaxDot,
            Settings::maxAmbushMaxDot);

        bool reloadNow = false;
        GetValue(ini, reloadNow, "Reload", "bReloadNow", "; Reload spell effects and conditions");

        GetValue(ini, debugLogging, "Debug", "bDebugLogging", "; Toggle debug logging");
        GetValue(ini, logDecisionDetails, "Debug", "bLogDecisionDetails", "; Log detailed detection decision data (debug only)");
        GetValue(ini, decisionLogInterval, "Debug", "iDecisionLogEvery", "; Decision log interval in detection calls (0 = off)");

        GetValue(ini, requireCombat, "Encounter", "bRequireCombat", "; Require player to be in combat");
        GetValue(ini, requireCombatTarget, "Encounter", "bRequireCombatTarget", "; Require detecting actor to have player as combat target");
        GetValue(ini, requireLineOfSight, "Encounter", "bRequireLineOfSight", "; Require line of sight (hasLOS) to player");
        GetValue(ini, triggerOnSpotted, "Encounter", "bTriggerOnSpotted", "; Trigger when spotted flag is true (ignores score threshold)");
        GetValue(ini, combatEndGraceMs, "Encounter", "iCombatEndGraceMs", "; Grace period (ms) before combat session is considered ended");
        GetValue(ini, globalMinGapMs, "Encounter", "iGlobalMinGapMs", "; Minimum gap (ms) between any two trigger family procs");
        GetValue(ini, familyCooldownMs, "Encounter", "iFamilyCooldownMs", "; Per-family cooldown (ms), additional to one-shot token per encounter");
        GetValue(ini, rejectMarkedForDeletionActors, "Encounter", "bRejectMarkedForDeletionActors", "; Ignore detections from actors marked for deletion");
        GetValue(ini, strictRejectDead, "Encounter", "bStrictRejectDead", "; Reject detections from actors where IsDead() returns true");

        CSimpleIniA orderedIni;
        orderedIni.SetUnicode();

        auto setBool = [&](const char* a_section, const char* a_key, const bool a_value, const char* a_comment) {
            orderedIni.SetValue(a_section, a_key, a_value ? "true" : "false", a_comment, true);
        };
        auto setInt = [&](const char* a_section, const char* a_key, const std::uint32_t a_value, const char* a_comment) {
            const auto value = std::to_string(a_value);
            orderedIni.SetValue(a_section, a_key, value.c_str(), a_comment, true);
        };
        auto setFloat = [&](const char* a_section, const char* a_key, const float a_value, const char* a_comment) {
            const auto value = std::to_string(a_value);
            orderedIni.SetValue(a_section, a_key, value.c_str(), a_comment, true);
        };

        setBool("General", "bEnableShadowOpportunist", enableShadowOpportunist, "; Toggle Shadow Opportunist trigger family");
        setBool("General", "bEnableShadowVanisher", enableShadowVanisher, "; Toggle Shadow Vanisher trigger family");
        setBool("General", "bEnableEffectFeedback", enableEffectFeedback, "; Toggle visuals and sound");
        setBool("General", "bRequireOpportunistPerk", requireOpportunistPerk, "; Require the Shadow Opportunist perk for SneakDetected");
        setBool("General", "bRequireVanisherPerk", requireVanisherPerk, "; Require the Shadow Vanisher perk for AmbushHit");

        setInt("Effects", "iDuration", duration, "; Duration (seconds) for the effect");
        setInt("Effects", "iCooldownSeconds", cooldownSeconds, "; Cooldown (seconds) after trigger before it can trigger again");
        setInt("Effects", "iSlowTimePercent", slowTimePercent, "; Slow-time scale percentage (100 = normal time, 20 = original mod behavior)");

        setBool("Conditions", "bRequireSneaking", requireSneaking, "; Require player to be sneaking");
        setBool("Conditions", "bAmbushRequireFlankGate", ambushRequireFlankGate, "; Require ambush attacker to be side/back of player");
        setFloat("Conditions", "fAmbushMaxDot", ambushMaxDot, "; Front-hemisphere dot threshold for ambush gate (0.0=90deg, 0.2=~78deg)");
        setBool("Conditions", "bRequireHostile", requireHostile, "; Require detecting actor to be hostile to player");

        setBool("Reload", "bReloadNow", reloadNow, "; Reload spell effects and conditions");

        setBool("Debug", "bDebugLogging", debugLogging, "; Toggle debug logging");
        setBool("Debug", "bLogDecisionDetails", logDecisionDetails, "; Log detailed detection decision data (debug only)");
        setInt("Debug", "iDecisionLogEvery", decisionLogInterval, "; Decision log interval in detection calls (0 = off)");

        setBool("Encounter", "bRequireCombat", requireCombat, "; Require player to be in combat");
        setBool("Encounter", "bRequireCombatTarget", requireCombatTarget, "; Require detecting actor to have player as combat target");
        setBool("Encounter", "bRequireLineOfSight", requireLineOfSight, "; Require line of sight (hasLOS) to player");
        setBool("Encounter", "bTriggerOnSpotted", triggerOnSpotted, "; Trigger when spotted flag is true (ignores score threshold)");
        setInt("Encounter", "iCombatEndGraceMs", combatEndGraceMs, "; Grace period (ms) before combat session is considered ended");
        setInt("Encounter", "iGlobalMinGapMs", globalMinGapMs, "; Minimum gap (ms) between any two trigger family procs");
        setInt("Encounter", "iFamilyCooldownMs", familyCooldownMs, "; Per-family cooldown (ms), additional to one-shot token per encounter");
        setBool("Encounter", "bRejectMarkedForDeletionActors", rejectMarkedForDeletionActors, "; Ignore detections from actors marked for deletion");
        setBool("Encounter", "bStrictRejectDead", strictRejectDead, "; Reject detections from actors where IsDead() returns true");

        const auto saveResult = orderedIni.SaveFile(path.string().c_str());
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
        const auto iniPath = GetIniPath();
        logger::info(
            "Canonical SKSE config path: {} (exists={})",
            iniPath.string(),
            std::filesystem::exists(iniPath, ec));
    }

    std::filesystem::path Settings::GetIniPath()
    {
        const auto iniName = std::format("{}.ini", Plugin::NAME);
        const auto suffix = std::filesystem::path("SKSE") / "Plugins" / iniName;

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

}
