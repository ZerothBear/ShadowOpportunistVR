#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string_view>
#include <vector>

#include "RE/Skyrim.h"
#include "REL/Relocation.h"

#include "hooks/detection/EncounterState.h"

namespace shadow::hooks::detail
{
    inline constexpr RE::FormID kShadowOpportunistSpellID = 0x1;
    inline constexpr RE::FormID kShadowOpportunistFeedbackSpellID = 0x2;
    inline constexpr RE::FormID kShadowVanisherSpellID = 0x7;
    inline constexpr RE::FormID kShadowVanisherFeedbackSpellID = 0x8;
    inline constexpr std::uint64_t kSneakGraceMs = 200;

    extern std::atomic<std::int32_t> combatThreshold;
    extern std::atomic<bool> taskQueued;
    extern std::atomic<std::uint32_t> detectionTick;
    extern std::atomic<std::uint64_t> lastApplyMs;
    extern std::atomic<std::uint64_t> lastPlayerSneakMs;
    extern std::atomic<std::uint32_t> lastDurationApplied;
    extern std::atomic<std::uint32_t> lastSlowTimePercentApplied;
    extern std::atomic<std::uint64_t> effectActiveUntilMs;
    extern std::mutex encounterStateMutex;
    extern SO::Detection::EncounterState g_encounterState;
    extern RE::SpellItem* shadowOpportunistSpell;
    extern RE::SpellItem* shadowOpportunistFeedbackSpell;
    extern RE::SpellItem* shadowVanisherSpell;
    extern RE::SpellItem* shadowVanisherFeedbackSpell;
    extern std::vector<RE::BGSPerk*> requiredOpportunistPerks;
    extern std::vector<RE::BGSPerk*> requiredVanisherPerks;

    struct SneakState
    {
        bool effective{ false };
        bool actorSneak{ false };
        bool forceSneak{ false };
        bool graphSneak{ false };
        bool graphCrouch{ false };
        bool grace{ false };
    };

    enum class DetectionRejectReason
    {
        None,
        TargetNull,
        TargetNotPlayer,
        SelfNull,
        SelfDeleted,
        SelfDead,
        SelfMarkedForDeletion,
        RequireCombat,
        RequireSneaking,
        RequireHostile,
        RequireCombatTarget,
        RequireLineOfSight
    };

    const char* ToString(DetectionRejectReason reason) noexcept;
    SneakState QuerySneakState(RE::Actor* actor, std::uint64_t nowMs);
    bool ValidateCallsite(const REL::Relocation<std::uintptr_t>& loc, std::string_view name);
    RE::PlayerCharacter* GetValidatedPlayer();
    bool CheckEffectPrerequisites(SO::Detection::TriggerFamily family);
    bool IsFamilyEnabled(SO::Detection::TriggerFamily family) noexcept;
    DetectionRejectReason GetDetectionRejectReason(RE::Actor* self, RE::Actor* target, const bool* hasLOS, const SneakState& sneaking);
    std::uint64_t NowMs();
    bool IsOnCooldown(std::uint64_t nowMs);
    bool SelectSpellsForFamily(SO::Detection::TriggerFamily family, RE::SpellItem*& mainSpell, RE::SpellItem*& feedbackSpell) noexcept;
    const char* SafeName(RE::Actor* actor);
    void LogDecisionDetails(RE::Actor* self,
                            RE::Actor* target,
                            const std::int32_t* score,
                            const bool* hasLOS,
                            const bool* spotted,
                            const SneakState& sneakingState,
                            std::int32_t reqLevel,
                            DetectionRejectReason rejectReason,
                            bool onCooldown,
                            std::uint32_t tick,
                            bool force);

    void ResolveRequiredPerks();
    void ApplyEffectTuning(std::uint32_t duration, std::uint32_t slowTimePercent);
    void Apply(SO::Detection::TriggerFamily family) noexcept;

    SO::Detection::EncounterConfig BuildEncounterConfig();
    bool IsEffectCurrentlyActive(std::uint64_t nowMs);
}
