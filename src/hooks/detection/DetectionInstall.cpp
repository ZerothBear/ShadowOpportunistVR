#include "PCH.h"

#include "hooks/DetectionHooks.h"
#include "hooks/ambush/AmbushHitEvents.h"
#include "hooks/detection/DetectionShared.h"

#include "config/Settings.h"
#include "RE/M/Misc.h"

namespace shadow::hooks::detail
{
    void ResolveRequiredPerks()
    {
        auto* settings = shadow::config::Settings::GetSingleton();
        requiredOpportunistPerks.clear();
        requiredVanisherPerks.clear();

        if (settings->requireOpportunistPerk) {
            requiredOpportunistPerks.reserve(1);
            requiredOpportunistPerks.push_back(stl::require_form<RE::BGSPerk>(
                shadow::config::Settings::pluginNamePerk,
                shadow::config::Settings::defaultOpportunistPerkID,
                "bRequireOpportunistPerk"));
            logger::info(
                "Resolved opportunist perk {}|0x{:06X}",
                shadow::config::Settings::pluginNamePerk,
                shadow::config::Settings::defaultOpportunistPerkID);
        }

        if (settings->requireVanisherPerk) {
            requiredVanisherPerks.reserve(1);
            requiredVanisherPerks.push_back(stl::require_form<RE::BGSPerk>(
                shadow::config::Settings::pluginNamePerk,
                shadow::config::Settings::defaultVanisherPerkID,
                "bRequireVanisherPerk"));
            logger::info(
                "Resolved vanisher perk {}|0x{:06X}",
                shadow::config::Settings::pluginNamePerk,
                shadow::config::Settings::defaultVanisherPerkID);
        }
    }

    void ApplyEffectTuning(const std::uint32_t duration, const std::uint32_t slowTimePercent)
    {
        auto cloneEffects = [&](const RE::BSTArray<RE::Effect*>& source, const bool overrideMagnitude) {
            RE::BSTArray<RE::Effect*> result;
            for (const auto* effect : source) {
                if (effect) {
                    auto* cloned = new RE::Effect(*effect);
                    cloned->effectItem.duration = duration;
                    if (overrideMagnitude && cloned->effectItem.magnitude > 0.0F) {
                        cloned->effectItem.magnitude = static_cast<float>(slowTimePercent) / 100.0F;
                    }
                    result.emplace_back(cloned);
                }
            }
            return result;
        };

        shadowOpportunistSpell->effects = cloneEffects(shadowOpportunistSpell->effects, true);
        shadowOpportunistFeedbackSpell->effects = cloneEffects(shadowOpportunistFeedbackSpell->effects, false);
        shadowVanisherSpell->effects = cloneEffects(shadowVanisherSpell->effects, true);
        shadowVanisherFeedbackSpell->effects = cloneEffects(shadowVanisherFeedbackSpell->effects, false);
        lastDurationApplied.store(duration, std::memory_order_release);
        lastSlowTimePercentApplied.store(slowTimePercent, std::memory_order_release);
        logger::info(
            "Effect tuning overridden: duration={}s cooldown={}s slowTime={}%",
            duration,
            shadow::config::Settings::GetSingleton()->cooldownSeconds,
            slowTimePercent);
    }
}

namespace shadow::hooks
{
    void Install() noexcept
    {
        logger::info("Installing hooks...");
        detail::shadowOpportunistSpell = stl::require_form<RE::SpellItem>(
            shadow::config::Settings::pluginName,
            detail::kShadowOpportunistSpellID);
        detail::shadowOpportunistFeedbackSpell = stl::require_form<RE::SpellItem>(
            shadow::config::Settings::pluginName,
            detail::kShadowOpportunistFeedbackSpellID);
        detail::shadowVanisherSpell = stl::require_form<RE::SpellItem>(
            shadow::config::Settings::pluginName,
            detail::kShadowVanisherSpellID);
        detail::shadowVanisherFeedbackSpell = stl::require_form<RE::SpellItem>(
            shadow::config::Settings::pluginName,
            detail::kShadowVanisherFeedbackSpellID);
        logger::info(
            "Resolved forms: sneakSpell={} sneakFeedback={} ambushSpell={} ambushFeedback={}",
            detail::kShadowOpportunistSpellID,
            detail::kShadowOpportunistFeedbackSpellID,
            detail::kShadowVanisherSpellID,
            detail::kShadowVanisherFeedbackSpellID);

        auto* settings = shadow::config::Settings::GetSingleton();
        detail::ApplyEffectTuning(settings->duration, settings->slowTimePercent);

        detail::ResolveRequiredPerks();
        logger::info(
            "Resolved required perks: opportunist={} vanisher={}",
            detail::requiredOpportunistPerks.size(),
            detail::requiredVanisherPerks.size());

        if (auto* gsCollection = RE::GameSettingCollection::GetSingleton()) {
            if (const auto* gs = gsCollection->GetSetting("iCombatStealthPointSneakDetectionThreshold")) {
                detail::combatThreshold.store(gs->GetSInt(), std::memory_order_release);
                logger::info("Combat detection threshold: {}", detail::combatThreshold.load());
            }
        }

        // SSE: Down p DoDetectionJob_140719990+526 call Actor__CalculateDetection_1405FD870
        // AE: Down p DoDetectionJob_1407B0710+67B call Actor__CalculateDetection_140690870
        const REL::Relocation calculateDetectionLoc{
            REL::RelocationID(41659, 42742, 41659),
            REL::Relocate(0x526, 0x67B, 0x526)
        };
        if (detail::ValidateCallsite(calculateDetectionLoc, "CalculateDetection")) {
            logger::info("Hooking CalculateDetection at 0x{:X}", calculateDetectionLoc.address());
            stl::write_thunk_call<DetectionCalculationHook>(calculateDetectionLoc);
        }

        SO::Ambush::Install();

        logger::info("Hooks installed successfully");
    }

    void ReloadSettings() noexcept
    {
        auto* settings = shadow::config::Settings::GetSingleton();
        settings->Load();

        detail::ResolveRequiredPerks();
        logger::info(
            "Resolved required perks: opportunist={} vanisher={}",
            detail::requiredOpportunistPerks.size(),
            detail::requiredVanisherPerks.size());

        if (detail::shadowOpportunistSpell &&
            detail::shadowOpportunistFeedbackSpell &&
            detail::shadowVanisherSpell &&
            detail::shadowVanisherFeedbackSpell) {
            const auto duration = settings->duration;
            const auto lastDuration = detail::lastDurationApplied.load(std::memory_order_acquire);
            const auto slowTimePercent = settings->slowTimePercent;
            const auto lastSlowTimePercent = detail::lastSlowTimePercentApplied.load(std::memory_order_acquire);
            if (duration != lastDuration || slowTimePercent != lastSlowTimePercent) {
                detail::ApplyEffectTuning(duration, slowTimePercent);
            }
        } else {
            logger::warn("Reload settings: spells not resolved yet; effect tuning not updated");
        }

        if (auto* gsCollection = RE::GameSettingCollection::GetSingleton()) {
            if (const auto* gs = gsCollection->GetSetting("iCombatStealthPointSneakDetectionThreshold")) {
                detail::combatThreshold.store(gs->GetSInt(), std::memory_order_release);
                logger::info("Combat detection threshold: {}", detail::combatThreshold.load());
            }
        }

        logger::info("Encounter config: graceMs={} gapMs={} familyCdMs={}",
            settings->combatEndGraceMs, settings->globalMinGapMs, settings->familyCooldownMs);

        logger::info("Settings reloaded");
        RE::SendHUDMessage::ShowHUDMessage("Shadow Opportunist VR: settings reloaded");
    }
}
