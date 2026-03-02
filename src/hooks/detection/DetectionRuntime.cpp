#include "PCH.h"

#include "hooks/DetectionHooks.h"
#include "hooks/detection/DetectionShared.h"

#include "config/Settings.h"

namespace shadow::hooks::detail
{
    void Apply(const SO::Detection::TriggerFamily family) noexcept
    {
        RE::SpellItem* mainSpell = nullptr;
        RE::SpellItem* feedbackSpell = nullptr;
        if (!SelectSpellsForFamily(family, mainSpell, feedbackSpell) || !CheckEffectPrerequisites(family)) {
            if (shadow::config::Settings::GetSingleton()->debugLogging) {
                logger::debug(
                    "Apply aborted: resources or perks invalid (family={}({}))",
                    static_cast<std::uint8_t>(family),
                    SO::Detection::ToString(family));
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
                logger::debug("Effect on cooldown ({}s)", shadow::config::Settings::GetSingleton()->cooldownSeconds);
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
                logger::debug(
                    "Casting feedback spell (family={}({}))",
                    static_cast<std::uint8_t>(family),
                    SO::Detection::ToString(family));
            }
            magicCaster->CastSpellImmediate(
                feedbackSpell,
                false,
                player,
                1.0f,
                false,
                0.0f,
                player);
        }

        if (shadow::config::Settings::GetSingleton()->debugLogging) {
            logger::debug(
                "Casting main effect spell (family={}({}))",
                static_cast<std::uint8_t>(family),
                SO::Detection::ToString(family));
        }
        magicCaster->CastSpellImmediate(
            mainSpell,
            !shadow::config::Settings::GetSingleton()->enableEffectFeedback,
            player,
            1.0f,
            false,
            0.0f,
            player);

        lastApplyMs.store(nowMs, std::memory_order_release);

        const auto durationMs = static_cast<std::uint64_t>(
            shadow::config::Settings::GetSingleton()->duration) * 1000;
        effectActiveUntilMs.store(nowMs + durationMs, std::memory_order_release);

        if (shadow::config::Settings::GetSingleton()->debugLogging) {
            logger::debug(
                "Effect cast complete (family={}({}))",
                static_cast<std::uint8_t>(family),
                SO::Detection::ToString(family));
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

        if (target && target->IsPlayerRef()) {
            const auto cfg = detail::BuildEncounterConfig();
            std::lock_guard lock(detail::encounterStateMutex);
            SO::Detection::UpdateEncounterFsm(
                detail::g_encounterState,
                target->IsInCombat(),
                nowMs,
                cfg,
                settings->debugLogging);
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

        const bool shouldApply = scoreAtThreshold || (settings->triggerOnSpotted && spottedVal);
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

        if (!settings->enableShadowOpportunist) {
            if (settings->debugLogging) {
                const auto interval = settings->decisionLogInterval;
                if (interval > 0 && tick % interval == 0) {
                    logger::debug("SneakDetected disabled: bEnableShadowOpportunist=false");
                }
            }
            return;
        }

        if (shouldApply && !onCooldown) {
            const auto cfg = detail::BuildEncounterConfig();
            SO::Detection::TriggerReject triggerReject = SO::Detection::TriggerReject::None;
            bool bypassFsm = false;
            bool queueAccepted = false;
            std::uint64_t encounterId = 0;

            {
                std::lock_guard lock(detail::encounterStateMutex);

                triggerReject = SO::Detection::CanTriggerFamily(
                    detail::g_encounterState,
                    SO::Detection::TriggerFamily::SneakDetected,
                    nowMs,
                    cfg,
                    detail::IsEffectCurrentlyActive(nowMs));

                // Allow out-of-combat triggers when requireCombat is disabled and
                // FSM is Idle (not EndPending), preserving token integrity.
                bypassFsm = triggerReject == SO::Detection::TriggerReject::NotInCombat &&
                            !settings->requireCombat &&
                            detail::g_encounterState.fsm == SO::Detection::EncounterFsmState::Idle;
                encounterId = detail::g_encounterState.encounterId;

                if (triggerReject == SO::Detection::TriggerReject::None || bypassFsm) {
                    if (!detail::taskQueued.exchange(true, std::memory_order_acq_rel)) {
                        // Mark token only when a task is actually queued.
                        if (triggerReject == SO::Detection::TriggerReject::None) {
                            SO::Detection::MarkFamilyTriggered(
                                detail::g_encounterState,
                                SO::Detection::TriggerFamily::SneakDetected,
                                nowMs);
                        }
                        encounterId = detail::g_encounterState.encounterId;
                        queueAccepted = true;
                    }
                }
            }

            if (triggerReject != SO::Detection::TriggerReject::None && !bypassFsm) {
                if (settings->debugLogging) {
                    logger::debug(
                        "Trigger rejected: family=SneakDetected encounter={} reject={}({})",
                        encounterId,
                        static_cast<std::uint8_t>(triggerReject),
                        SO::Detection::ToString(triggerReject));
                }
                return;
            }

            if (queueAccepted) {
                if (settings->debugLogging) {
                    logger::debug(
                        "TRIGGER_OK family=0(SneakDetected) encounter={} nowMs={} score={} threshold={}",
                        encounterId,
                        nowMs,
                        score ? *score : -1,
                        detail::combatThreshold.load());
                }

                // Run on game thread to safely cast spells and touch game state.
                SKSE::GetTaskInterface()->AddTask([] {
                    detail::taskQueued.store(false, std::memory_order_release);
                    detail::Apply(SO::Detection::TriggerFamily::SneakDetected);
                });
            }
        }
    }
}
