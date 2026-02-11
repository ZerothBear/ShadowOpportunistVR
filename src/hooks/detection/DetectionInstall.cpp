#include "PCH.h"

#include "hooks/DetectionHooks.h"
#include "hooks/detection/DetectionShared.h"

#include "config/Settings.h"
#include "RE/M/Misc.h"

namespace shadow::hooks::detail
{
    void ResolveRequiredPerks()
    {
        auto* settings = shadow::config::Settings::GetSingleton();
        if (!settings->requirePerk) {
            return;
        }

        if (!settings->requiredPerks.empty()) {
            requiredPerks.reserve(settings->requiredPerks.size());
            for (auto&& [plugin, id] : settings->requiredPerks) {
                requiredPerks.push_back(stl::require_form<RE::BGSPerk>(plugin, id, "sRequiredPerks"));
                logger::info("Resolved perk {}|0x{:06X}", plugin, id);
            }
            return;
        }

        requiredPerks.reserve(1);
        requiredPerks.push_back(stl::require_form<RE::BGSPerk>(
            shadow::config::Settings::pluginNamePerk,
            shadow::config::Settings::defaultRequiredPerkID,
            "bRequirePerk"));
        logger::info("Resolved default perk {}|0x{:06X}", shadow::config::Settings::pluginNamePerk, shadow::config::Settings::defaultRequiredPerkID);
    }

    void ModifyEffectsDuration(const std::uint32_t duration)
    {
        auto cloneEffectsWithDuration = [&](const RE::BSTArray<RE::Effect*>& source) {
            RE::BSTArray<RE::Effect*> result;
            for (const auto* effect : source) {
                if (effect) {
                    auto* cloned = new RE::Effect(*effect);
                    cloned->effectItem.duration = duration;
                    result.emplace_back(cloned);
                }
            }
            return result;
        };

        shadowOpportunistSpell->effects = cloneEffectsWithDuration(shadowOpportunistSpell->effects);
        shadowOpportunistFeedbackSpell->effects = cloneEffectsWithDuration(shadowOpportunistFeedbackSpell->effects);
        lastDurationApplied.store(duration, std::memory_order_release);
        logger::info("Effect duration overridden to {}s", duration);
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
        logger::info(
            "Resolved forms: spell={}, feedback={}",
            detail::kShadowOpportunistSpellID,
            detail::kShadowOpportunistFeedbackSpellID);

        if (const auto duration = shadow::config::Settings::GetSingleton()->duration;
            duration != shadow::config::Settings::defaultDuration) {
            detail::ModifyEffectsDuration(duration);
        } else {
            detail::lastDurationApplied.store(duration, std::memory_order_release);
        }

        detail::ResolveRequiredPerks();
        if (!detail::requiredPerks.empty()) {
            logger::info("Resolved {} required perks", detail::requiredPerks.size());
        }

        if (shadow::config::Settings::GetSingleton()->enableSlowTimeImmunity) {
            logger::warn("bSlowTimePlayerImmunity is enabled, but this build does not hook SetMagicTimeSlowdown; immunity is inactive.");
        }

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

        logger::info("Hooks installed successfully");
    }

    void ReloadSettings() noexcept
    {
        auto* settings = shadow::config::Settings::GetSingleton();
        settings->Load();

        detail::requiredPerks.clear();
        detail::ResolveRequiredPerks();
        if (!detail::requiredPerks.empty()) {
            logger::info("Resolved {} required perks", detail::requiredPerks.size());
        }

        if (detail::shadowOpportunistSpell && detail::shadowOpportunistFeedbackSpell) {
            const auto duration = settings->duration;
            const auto last = detail::lastDurationApplied.load(std::memory_order_acquire);
            if (duration != last) {
                detail::ModifyEffectsDuration(duration);
            }
        } else {
            logger::warn("Reload settings: spells not resolved yet; duration not updated");
        }

        if (auto* gsCollection = RE::GameSettingCollection::GetSingleton()) {
            if (const auto* gs = gsCollection->GetSetting("iCombatStealthPointSneakDetectionThreshold")) {
                detail::combatThreshold.store(gs->GetSInt(), std::memory_order_release);
                logger::info("Combat detection threshold: {}", detail::combatThreshold.load());
            }
        }

        logger::info("Settings reloaded");
        RE::DebugMessageBox("Shadow Opportunist: settings reloaded");
    }
}
