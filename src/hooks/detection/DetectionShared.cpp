#include "PCH.h"

#include "hooks/detection/DetectionShared.h"

#include "config/Settings.h"

#include "RE/B/BSFixedString.h"

#include <chrono>
#include <limits>

namespace shadow::hooks::detail
{
    std::atomic<std::int32_t> combatThreshold{ 70 };
    std::atomic<bool> taskQueued{ false };
    std::atomic<std::uint32_t> detectionTick{ 0 };
    std::atomic<std::uint64_t> lastApplyMs{ 0 };
    std::atomic<std::uint64_t> lastPlayerSneakMs{ 0 };
    std::atomic<std::uint32_t> lastDurationApplied{ shadow::config::Settings::defaultDuration };
    std::atomic<std::uint32_t> lastSlowTimePercentApplied{ shadow::config::Settings::defaultSlowTimePercent };
    std::atomic<std::uint64_t> effectActiveUntilMs{ 0 };
    std::mutex encounterStateMutex{};
    SO::Detection::EncounterState g_encounterState{};
    RE::SpellItem* shadowOpportunistSpell = nullptr;
    RE::SpellItem* shadowOpportunistFeedbackSpell = nullptr;
    RE::SpellItem* shadowVanisherSpell = nullptr;
    RE::SpellItem* shadowVanisherFeedbackSpell = nullptr;
    std::vector<RE::BGSPerk*> requiredOpportunistPerks;
    std::vector<RE::BGSPerk*> requiredVanisherPerks;

    const char* ToString(const DetectionRejectReason reason) noexcept
    {
        switch (reason) {
        case DetectionRejectReason::None:
            return "none";
        case DetectionRejectReason::TargetNull:
            return "target_null";
        case DetectionRejectReason::TargetNotPlayer:
            return "target_not_player";
        case DetectionRejectReason::SelfNull:
            return "self_null";
        case DetectionRejectReason::SelfDeleted:
            return "self_deleted";
        case DetectionRejectReason::SelfDead:
            return "self_dead";
        case DetectionRejectReason::SelfMarkedForDeletion:
            return "self_marked_for_deletion";
        case DetectionRejectReason::RequireCombat:
            return "require_combat";
        case DetectionRejectReason::RequireSneaking:
            return "require_sneaking";
        case DetectionRejectReason::RequireHostile:
            return "require_hostile";
        case DetectionRejectReason::RequireCombatTarget:
            return "require_combat_target";
        case DetectionRejectReason::RequireLineOfSight:
            return "require_line_of_sight";
        }

        return "unknown";
    }

    SneakState QuerySneakState(RE::Actor* actor, const std::uint64_t nowMs)
    {
        SneakState state{};
        if (!actor) {
            return state;
        }

        state.actorSneak = actor->IsSneaking();

        if (auto* actorState = actor->AsActorState()) {
            state.forceSneak = actorState->actorState2.forceSneak != 0;
        }

        bool graphValue = false;
        static const RE::BSFixedString kGraphSneak("bIsSneaking");
        static const RE::BSFixedString kGraphCrouch("bIsCrouching");
        if (actor->GetGraphVariableBool(kGraphSneak, graphValue)) {
            state.graphSneak = graphValue;
        }
        if (actor->GetGraphVariableBool(kGraphCrouch, graphValue)) {
            state.graphCrouch = graphValue;
        }

        state.effective = state.actorSneak || state.forceSneak || state.graphSneak || state.graphCrouch;

        if (actor->IsPlayerRef()) {
            if (state.effective) {
                lastPlayerSneakMs.store(nowMs, std::memory_order_release);
            } else {
                const auto last = lastPlayerSneakMs.load(std::memory_order_acquire);
                if (last != 0 && (nowMs - last) <= kSneakGraceMs) {
                    state.grace = true;
                    state.effective = true;
                }
            }
        }

        return state;
    }

    bool ValidateCallsite(const REL::Relocation<std::uintptr_t>& loc, const std::string_view name)
    {
        const auto addr = loc.address();
        if (!addr) {
            logger::error("Relocation address for {} is null; skipping hook", name);
            return false;
        }

        const auto opcode = *reinterpret_cast<std::uint8_t*>(addr);
        if (opcode != 0xE8) {
            logger::warn("Unexpected opcode at {} hook site (0x{:X}); expected call (0xE8). Skipping hook.", name, addr);
            return false;
        }

        return true;
    }

    RE::PlayerCharacter* GetValidatedPlayer()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            logger::error("Invalid player reference");
        }
        return player;
    }

    bool IsFamilyEnabled(const SO::Detection::TriggerFamily family) noexcept
    {
        const auto* settings = shadow::config::Settings::GetSingleton();

        switch (family) {
        case SO::Detection::TriggerFamily::SneakDetected:
            return settings->enableShadowOpportunist;
        case SO::Detection::TriggerFamily::AmbushHit:
            return settings->enableShadowVanisher;
        case SO::Detection::TriggerFamily::Count:
            break;
        }

        return false;
    }

    bool CheckEffectPrerequisites(const SO::Detection::TriggerFamily family)
    {
        const auto* settings = shadow::config::Settings::GetSingleton();
        if (!IsFamilyEnabled(family)) {
            logger::debug(
                "Trigger family disabled in settings: family={}({})",
                static_cast<std::uint8_t>(family),
                SO::Detection::ToString(family));
            return false;
        }

        const auto* player = GetValidatedPlayer();
        if (!player) {
            return false;
        }

        bool requirePerk = false;
        const std::vector<RE::BGSPerk*>* requiredPerkSet = nullptr;
        switch (family) {
        case SO::Detection::TriggerFamily::SneakDetected:
            requirePerk = settings->requireOpportunistPerk;
            requiredPerkSet = &requiredOpportunistPerks;
            break;
        case SO::Detection::TriggerFamily::AmbushHit:
            requirePerk = settings->requireVanisherPerk;
            requiredPerkSet = &requiredVanisherPerks;
            break;
        case SO::Detection::TriggerFamily::Count:
            return false;
        }

        if (requirePerk && (!requiredPerkSet || !stl::has_all_required_perks(player, *requiredPerkSet))) {
            logger::debug(
                "Missing required perk(s): family={}({})",
                static_cast<std::uint8_t>(family),
                SO::Detection::ToString(family));
            return false;
        }

        return true;
    }

    bool SelectSpellsForFamily(const SO::Detection::TriggerFamily family, RE::SpellItem*& mainSpell, RE::SpellItem*& feedbackSpell) noexcept
    {
        switch (family) {
        case SO::Detection::TriggerFamily::SneakDetected:
            mainSpell = shadowOpportunistSpell;
            feedbackSpell = shadowOpportunistFeedbackSpell;
            return mainSpell && feedbackSpell;
        case SO::Detection::TriggerFamily::AmbushHit:
            mainSpell = shadowVanisherSpell;
            feedbackSpell = shadowVanisherFeedbackSpell;
            return mainSpell && feedbackSpell;
        case SO::Detection::TriggerFamily::Count:
            break;
        }

        mainSpell = nullptr;
        feedbackSpell = nullptr;
        return false;
    }

    DetectionRejectReason GetDetectionRejectReason(RE::Actor* self, RE::Actor* target, const bool* hasLOS, const SneakState& sneaking)
    {
        if (!target) {
            return DetectionRejectReason::TargetNull;
        }
        if (!target->IsPlayerRef()) {
            return DetectionRejectReason::TargetNotPlayer;
        }
        if (!self) {
            return DetectionRejectReason::SelfNull;
        }
        if (self->IsDeleted()) {
            return DetectionRejectReason::SelfDeleted;
        }
        const auto* settings = shadow::config::Settings::GetSingleton();
        if (settings->strictRejectDead && self->IsDead()) {
            return DetectionRejectReason::SelfDead;
        }

        if (settings->rejectMarkedForDeletionActors && self->IsMarkedForDeletion()) {
            return DetectionRejectReason::SelfMarkedForDeletion;
        }
        if (settings->requireCombat && !target->IsInCombat()) {
            return DetectionRejectReason::RequireCombat;
        }
        if (settings->requireSneaking && !sneaking.effective) {
            return DetectionRejectReason::RequireSneaking;
        }
        if (settings->requireHostile && !self->IsHostileToActor(target)) {
            return DetectionRejectReason::RequireHostile;
        }
        if (settings->requireCombatTarget && !self->IsCombatTarget(target)) {
            return DetectionRejectReason::RequireCombatTarget;
        }
        if (settings->requireLineOfSight && (!hasLOS || !*hasLOS)) {
            return DetectionRejectReason::RequireLineOfSight;
        }

        return DetectionRejectReason::None;
    }

    std::uint64_t NowMs()
    {
        return static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch())
                .count());
    }

    bool IsOnCooldown(const std::uint64_t nowMs)
    {
        const auto last = lastApplyMs.load(std::memory_order_acquire);
        if (last == 0) {
            return false;
        }

        const auto cooldownMs = static_cast<std::uint64_t>(shadow::config::Settings::GetSingleton()->cooldownSeconds) * 1000;
        if (cooldownMs == 0) {
            return false;
        }

        return (nowMs - last) < cooldownMs;
    }

    const char* SafeName(RE::Actor* actor)
    {
        if (!actor) {
            return "<null>";
        }

        const auto* name = actor->GetName();
        return name && *name ? name : "<unnamed>";
    }

    void LogDecisionDetails(RE::Actor* self,
                            RE::Actor* target,
                            const std::int32_t* score,
                            const bool* hasLOS,
                            const bool* spotted,
                            const SneakState& sneakingState,
                            const std::int32_t reqLevel,
                            const DetectionRejectReason rejectReason,
                            const bool onCooldown,
                            const std::uint32_t tick,
                            const bool force)
    {
        const auto* settings = shadow::config::Settings::GetSingleton();
        if (!settings->debugLogging || !settings->logDecisionDetails) {
            return;
        }

        const auto interval = settings->decisionLogInterval;
        const bool selfDeadReject = rejectReason == DetectionRejectReason::SelfDead;
        if (!force && !selfDeadReject && (interval == 0 || tick % interval != 0)) {
            return;
        }

        const auto scoreVal = score ? *score : (std::numeric_limits<std::int32_t>::min)();
        const bool spottedVal = spotted && *spotted;
        const bool isPlayer = target ? target->IsPlayerRef() : false;
        const bool inCombat = target ? target->IsInCombat() : false;
        const bool sneaking = sneakingState.effective;
        const bool hostile = (self && target) ? self->IsHostileToActor(target) : false;
        const bool targeting = (self && target) ? self->IsCombatTarget(target) : false;
        const bool los = hasLOS && *hasLOS;
        const bool selfDead = self && self->IsDead();
        const bool selfDeleted = self && self->IsDeleted();
        const bool selfMarkedForDeletion = self && self->IsMarkedForDeletion();
        const bool hasCurrentProcess = self && self->GetActorRuntimeData().currentProcess != nullptr;
        const bool is3DLoaded = self && self->Is3DLoaded();
        std::int32_t lifeState = -1;
        if (const auto* actorState = self ? self->AsActorState() : nullptr) {
            lifeState = static_cast<std::int32_t>(actorState->GetLifeState());
        }
        const bool scoreAtThreshold = score && *score >= combatThreshold.load(std::memory_order_acquire);
        const bool gatePassed = rejectReason == DetectionRejectReason::None;

        logger::debug(
            "Decision: self={} (0x{:X}) target={} (0x{:X}) player={} combat={} sneak={} (raw={} force={} graphS={} graphC={} grace={}) hostile={} hasLOS={} "
            "selfDead={} strictRejectDead={} score={} reqLevel={} threshold={} scoreAtThreshold={} spotted={} triggerOnSpotted={} cooldown={} queued={} reqCombat={} reqSneak={} reqHostile={} targeting={} reqTarget={} reqLOS={} rejectMarked={} gatePassed={} rejectReason={}",
            SafeName(self),
            self ? self->GetFormID() : 0,
            SafeName(target),
            target ? target->GetFormID() : 0,
            isPlayer,
            inCombat,
            sneaking,
            sneakingState.actorSneak,
            sneakingState.forceSneak,
            sneakingState.graphSneak,
            sneakingState.graphCrouch,
            sneakingState.grace,
            hostile,
            los,
            selfDead,
            settings->strictRejectDead,
            scoreVal,
            reqLevel,
            combatThreshold.load(),
            scoreAtThreshold,
            spottedVal,
            settings->triggerOnSpotted,
            onCooldown,
            taskQueued.load(std::memory_order_acquire),
            settings->requireCombat,
            settings->requireSneaking,
            settings->requireHostile,
            targeting,
            settings->requireCombatTarget,
            settings->requireLineOfSight,
            settings->rejectMarkedForDeletionActors,
            gatePassed,
            ToString(rejectReason));

        if (selfDeadReject) {
            logger::debug(
                "SelfDead reject details: self={} (0x{:X}) target={} (0x{:X}) isDead={} isDeleted={} isMarkedForDeletion={} lifeState={} hasCurrentProcess={} is3DLoaded={}",
                SafeName(self),
                self ? self->GetFormID() : 0,
                SafeName(target),
                target ? target->GetFormID() : 0,
                selfDead,
                selfDeleted,
                selfMarkedForDeletion,
                lifeState,
                hasCurrentProcess,
                is3DLoaded);
        }
    }

    SO::Detection::EncounterConfig BuildEncounterConfig()
    {
        const auto* s = shadow::config::Settings::GetSingleton();
        return {
            static_cast<std::uint64_t>(s->combatEndGraceMs),
            static_cast<std::uint64_t>(s->globalMinGapMs),
            static_cast<std::uint64_t>(s->familyCooldownMs)
        };
    }

    bool IsEffectCurrentlyActive(const std::uint64_t nowMs)
    {
        const auto until = effectActiveUntilMs.load(std::memory_order_acquire);
        return until != 0 && nowMs < until;
    }
}
