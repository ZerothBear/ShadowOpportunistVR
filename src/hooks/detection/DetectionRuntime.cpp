#include "PCH.h"

#include "hooks/DetectionHooks.h"
#include "hooks/detection/DetectionShared.h"

#include "config/Settings.h"

namespace shadow::hooks::detail
{
    void Apply() noexcept
    {
        if (!ValidateGameResources() || !CheckEffectPrerequisites()) {
            if (shadow::config::Settings::GetSingleton()->debugLogging) {
                logger::debug("Apply aborted: resources or perks invalid");
            }
            return;
        }

        auto* player = GetValidatedPlayer();
        if (!player) {
            return;
        }

        const auto nowMs = NowMs();
        if (IsOnCooldown(nowMs)) {
            if (shadow::config::Settings::GetSingleton()->debugLogging) {
                logger::debug("Effect on cooldown ({}s)", shadow::config::Settings::GetSingleton()->duration);
            }
            return;
        }

        auto* magicCaster = player->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant);
        if (!magicCaster) {
            logger::error("Invalid MagicTarget");
            return;
        }

        if (shadow::config::Settings::GetSingleton()->enableEffectFeedback) {
            if (shadow::config::Settings::GetSingleton()->debugLogging) {
                logger::debug("Casting feedback spell");
            }
            magicCaster->CastSpellImmediate(
                shadowOpportunistFeedbackSpell,
                false,
                player,
                1.0f,
                false,
                0.0f,
                player);
        }

        if (shadow::config::Settings::GetSingleton()->debugLogging) {
            logger::debug("Casting main effect spell");
        }
        magicCaster->CastSpellImmediate(
            shadowOpportunistSpell,
            !shadow::config::Settings::GetSingleton()->enableEffectFeedback,
            player,
            1.0f,
            false,
            0.0f,
            player);

        lastApplyMs.store(nowMs, std::memory_order_release);

        if (shadow::config::Settings::GetSingleton()->debugLogging) {
            logger::debug("Effect cast complete");
        }
    }
}

namespace shadow::hooks
{
    void DetectionCalculationHook::Thunk(RE::Actor* self,
                                         RE::Actor* target,
                                         std::int32_t* score,
                                         bool* spotted,
                                         bool* hasLOS,
                                         std::int32_t* reason,
                                         RE::NiPoint3* lastPos,
                                         std::int32_t* soundLvl,
                                         std::int32_t* unk8,
                                         std::int32_t* unk9) noexcept
    {
        func(self, target, score, spotted, hasLOS, reason, lastPos, soundLvl, unk8, unk9);

        const auto* settings = shadow::config::Settings::GetSingleton();
        const auto tick = detail::detectionTick.fetch_add(1, std::memory_order_relaxed);
        const auto nowMs = detail::NowMs();
        const auto sneakingState = detail::QuerySneakState(target, nowMs);
        if (settings->debugLogging) {
            const auto interval = settings->decisionLogInterval;
            if (interval > 0 && tick % interval == 0) {
                logger::debug(
                    "Detection tick {}: score={}, threshold={}, inCombat={}, sneaking={} (raw={} force={} graphS={} graphC={} grace={})",
                    tick,
                    score ? *score : -1,
                    detail::combatThreshold.load(),
                    target ? target->IsInCombat() : false,
                    sneakingState.effective,
                    sneakingState.actorSneak,
                    sneakingState.forceSneak,
                    sneakingState.graphSneak,
                    sneakingState.graphCrouch,
                    sneakingState.grace);
            }
        }

        const bool onCooldown = detail::IsOnCooldown(nowMs);
        const bool spottedVal = spotted && *spotted;
        std::int32_t reqLevel = 0;
        if (self && target) {
            reqLevel = self->RequestDetectionLevel(target);
        }
        const bool scoreAtThreshold = score && *score >= detail::combatThreshold.load(std::memory_order_acquire);
        const bool interesting = scoreAtThreshold ||
                                 spottedVal ||
                                 (target && target->IsPlayerRef() && (target->IsInCombat() || sneakingState.effective));
        const auto rejectReason = detail::GetDetectionRejectReason(self, target, hasLOS, sneakingState);

        if (rejectReason != detail::DetectionRejectReason::None) {
            detail::LogDecisionDetails(self, target, score, hasLOS, spotted, sneakingState, reqLevel, rejectReason, onCooldown, tick, interesting);
            return;
        }

        const bool shouldApply = scoreAtThreshold || (shadow::config::Settings::GetSingleton()->triggerOnSpotted && spottedVal);
        detail::LogDecisionDetails(
            self,
            target,
            score,
            hasLOS,
            spotted,
            sneakingState,
            reqLevel,
            detail::DetectionRejectReason::None,
            onCooldown,
            tick,
            interesting);

        if (shouldApply) {
            if (!detail::taskQueued.exchange(true, std::memory_order_acq_rel)) {
                if (shadow::config::Settings::GetSingleton()->debugLogging) {
                    logger::debug("Apply queued (score={} threshold={})", score ? *score : -1, detail::combatThreshold.load());
                }

                // Run on game thread to safely cast spells and touch game state.
                SKSE::GetTaskInterface()->AddTask([] {
                    detail::taskQueued.store(false, std::memory_order_release);
                    detail::Apply();
                });
            }
        }
    }
}
