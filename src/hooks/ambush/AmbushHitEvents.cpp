#include "PCH.h"

#include "hooks/ambush/AmbushHitEvents.h"

#include "config/Settings.h"
#include "hooks/detection/DetectionShared.h"

#include <array>

namespace SO::Ambush
{
    namespace detail
    {
        inline constexpr std::size_t kRejectCount =
            static_cast<std::size_t>(SO::Detection::TriggerReject::ConditionsNotMet) + 1;

        std::atomic<std::uint64_t> g_hitEventCount{ 0 };
        std::atomic<std::uint64_t> g_attemptCount{ 0 };
        std::atomic<std::uint64_t> g_triggerCount{ 0 };
        std::atomic<std::uint64_t> g_queueBusyCount{ 0 };
        std::atomic<std::uint64_t> g_rejectNoAttackerCount{ 0 };
        std::atomic<std::uint64_t> g_rejectFrontHemisphereCount{ 0 };
        std::array<std::atomic<std::uint64_t>, kRejectCount> g_rejectCounts{};
        std::atomic<bool> g_installed{ false };

        std::size_t ToRejectIndex(const SO::Detection::TriggerReject reject)
        {
            const auto idx = static_cast<std::size_t>(reject);
            return idx < kRejectCount ? idx : 0;
        }

        void CountReject(const SO::Detection::TriggerReject reject)
        {
            g_rejectCounts[ToRejectIndex(reject)].fetch_add(
                1, std::memory_order_relaxed);
        }

        void LogCounters(const shadow::config::Settings* settings, const std::uint64_t eventCount)
        {
            if (!settings || !settings->debugLogging) {
                return;
            }

            const auto interval = settings->decisionLogInterval;
            if (interval == 0 || (eventCount % interval) != 0) {
                return;
            }

            logger::debug(
                "AmbushHit stats: events={} attempts={} triggers={} queueBusy={} rejectNoAttacker={} rejectFrontHemisphere={} rejectNotInCombat={} rejectToken={} rejectCooldown={} rejectEffect={} rejectGlobalGap={}",
                g_hitEventCount.load(std::memory_order_relaxed),
                g_attemptCount.load(std::memory_order_relaxed),
                g_triggerCount.load(std::memory_order_relaxed),
                g_queueBusyCount.load(std::memory_order_relaxed),
                g_rejectNoAttackerCount.load(std::memory_order_relaxed),
                g_rejectFrontHemisphereCount.load(std::memory_order_relaxed),
                g_rejectCounts[static_cast<std::size_t>(SO::Detection::TriggerReject::NotInCombat)].load(std::memory_order_relaxed),
                g_rejectCounts[static_cast<std::size_t>(SO::Detection::TriggerReject::EncounterTokenUsed)].load(std::memory_order_relaxed),
                g_rejectCounts[static_cast<std::size_t>(SO::Detection::TriggerReject::Cooldown)].load(std::memory_order_relaxed),
                g_rejectCounts[static_cast<std::size_t>(SO::Detection::TriggerReject::EffectActive)].load(std::memory_order_relaxed),
                g_rejectCounts[static_cast<std::size_t>(SO::Detection::TriggerReject::GlobalGap)].load(std::memory_order_relaxed));
        }

        class HitEventSink final : public RE::BSTEventSink<RE::TESHitEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(
                const RE::TESHitEvent* a_event,
                RE::BSTEventSource<RE::TESHitEvent>*) override
            {
                const auto eventCount = g_hitEventCount.fetch_add(
                    1, std::memory_order_relaxed) + 1;
                auto* settings = shadow::config::Settings::GetSingleton();

                if (!a_event) {
                    LogCounters(settings, eventCount);
                    return RE::BSEventNotifyControl::kContinue;
                }

                auto* targetRef = a_event->target.get();
                auto* target = targetRef ? targetRef->As<RE::Actor>() : nullptr;
                if (!target || !target->IsPlayerRef()) {
                    LogCounters(settings, eventCount);
                    return RE::BSEventNotifyControl::kContinue;
                }
                if (!settings->enableShadowVanisher) {
                    if (settings->debugLogging) {
                        const auto interval = settings->decisionLogInterval;
                        if (interval > 0 && (eventCount % interval) == 0) {
                            logger::debug("AmbushHit disabled: bEnableShadowVanisher=false");
                        }
                    }
                    LogCounters(settings, eventCount);
                    return RE::BSEventNotifyControl::kContinue;
                }

                const auto nowMs = shadow::hooks::detail::NowMs();
                const auto cfg = shadow::hooks::detail::BuildEncounterConfig();
                g_attemptCount.fetch_add(1, std::memory_order_relaxed);
                const auto* causeRef = a_event->cause.get();
                auto* attacker = causeRef ? causeRef->As<RE::Actor>() : nullptr;
                bool bypassFsm = false;
                auto triggerReject = SO::Detection::TriggerReject::None;
                auto precheckReject = SO::Detection::AmbushPrecheckReject::None;
                float attackerDot = 1.0F;
                bool queueAccepted = false;
                bool queueBusy = false;
                std::uint64_t encounterId = 0;

                {
                    std::lock_guard lock(shadow::hooks::detail::encounterStateMutex);
                    SO::Detection::UpdateEncounterFsm(
                        shadow::hooks::detail::g_encounterState,
                        target->IsInCombat(),
                        nowMs,
                        cfg,
                        settings->debugLogging);
                    encounterId = shadow::hooks::detail::g_encounterState.encounterId;

                    if (shadow::hooks::detail::IsOnCooldown(nowMs)) {
                        triggerReject = SO::Detection::TriggerReject::Cooldown;
                    } else {
                        triggerReject = SO::Detection::TryTriggerAmbushReaction(
                            shadow::hooks::detail::g_encounterState,
                            target,
                            attacker,
                            nowMs,
                            cfg,
                            shadow::hooks::detail::IsEffectCurrentlyActive(nowMs),
                            settings->requireCombat,
                            settings->ambushRequireFlankGate,
                            settings->ambushMaxDot,
                            &bypassFsm,
                            &precheckReject,
                            &attackerDot);
                    }

                    if (triggerReject == SO::Detection::TriggerReject::None) {
                        if (!shadow::hooks::detail::taskQueued.exchange(
                                true, std::memory_order_acq_rel)) {
                            if (!bypassFsm) {
                                SO::Detection::MarkFamilyTriggered(
                                    shadow::hooks::detail::g_encounterState,
                                    SO::Detection::TriggerFamily::AmbushHit,
                                    nowMs);
                            }
                            encounterId = shadow::hooks::detail::g_encounterState.encounterId;
                            queueAccepted = true;
                        } else {
                            queueBusy = true;
                        }
                    }
                }

                if (triggerReject != SO::Detection::TriggerReject::None) {
                    CountReject(triggerReject);
                    if (precheckReject == SO::Detection::AmbushPrecheckReject::NoAttacker) {
                        g_rejectNoAttackerCount.fetch_add(1, std::memory_order_relaxed);
                    } else if (precheckReject == SO::Detection::AmbushPrecheckReject::FrontHemisphere) {
                        g_rejectFrontHemisphereCount.fetch_add(1, std::memory_order_relaxed);
                    }

                    if (settings->debugLogging) {
                        const auto interval = settings->decisionLogInterval;
                        const bool logDetail = interval > 0 && (eventCount % interval) == 0;
                        if (logDetail && precheckReject == SO::Detection::AmbushPrecheckReject::NoAttacker) {
                            logger::debug(
                                "ambush_reject=no_attacker encounter={} cause=0x{:X}",
                                encounterId,
                                causeRef ? causeRef->GetFormID() : 0);
                        } else if (logDetail && precheckReject == SO::Detection::AmbushPrecheckReject::FrontHemisphere) {
                            logger::debug(
                                "ambush_reject=front_hemisphere encounter={} dot={:.3f} threshold={:.3f} cause=0x{:X}",
                                encounterId,
                                attackerDot,
                                settings->ambushMaxDot,
                                causeRef ? causeRef->GetFormID() : 0);
                        }
                        logger::debug(
                            "Trigger rejected: family=AmbushHit encounter={} reject={}({})",
                            encounterId,
                            static_cast<std::uint8_t>(triggerReject),
                            SO::Detection::ToString(triggerReject));
                    }

                    LogCounters(settings, eventCount);
                    return RE::BSEventNotifyControl::kContinue;
                }

                if (queueAccepted) {
                    g_triggerCount.fetch_add(1, std::memory_order_relaxed);

                    if (settings->debugLogging) {
                        logger::debug(
                            "TRIGGER_OK family=1(AmbushHit) encounter={} nowMs={} cause=0x{:X}",
                            encounterId,
                            nowMs,
                            causeRef ? causeRef->GetFormID() : 0);
                    }

                    SKSE::GetTaskInterface()->AddTask([] {
                        shadow::hooks::detail::taskQueued.store(
                            false, std::memory_order_release);
                        shadow::hooks::detail::Apply(
                            SO::Detection::TriggerFamily::AmbushHit);
                    });
                } else if (queueBusy) {
                    g_queueBusyCount.fetch_add(1, std::memory_order_relaxed);

                    if (settings->debugLogging) {
                        logger::debug(
                            "AmbushHit skipped: apply task already queued (encounter={})",
                            encounterId);
                    }
                }

                LogCounters(settings, eventCount);
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        HitEventSink g_hitEventSink{};
    }

    void Install()
    {
        if (detail::g_installed.exchange(true, std::memory_order_acq_rel)) {
            logger::debug("[AmbushHit] TESHitEvent sink already installed.");
            return;
        }

        auto* holder = RE::ScriptEventSourceHolder::GetSingleton();
        if (!holder) {
            detail::g_installed.store(false, std::memory_order_release);
            logger::warn("[AmbushHit] ScriptEventSourceHolder missing; hit events not installed.");
            return;
        }

        holder->AddEventSink<RE::TESHitEvent>(&detail::g_hitEventSink);
        logger::info("[AmbushHit] Installed TESHitEvent sink.");
    }
}
