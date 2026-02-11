#pragma once

#include <atomic>
#include <cstdint>
#include <string_view>
#include <vector>

#include "RE/Skyrim.h"
#include "REL/Relocation.h"

namespace shadow::hooks::detail
{
    inline constexpr RE::FormID kShadowOpportunistSpellID = 0x1;
    inline constexpr RE::FormID kShadowOpportunistFeedbackSpellID = 0x2;
    inline constexpr std::uint64_t kSneakGraceMs = 1000;

    extern std::atomic<std::int32_t> combatThreshold;
    extern std::atomic<bool> taskQueued;
    extern std::atomic<std::uint32_t> detectionTick;
    extern std::atomic<std::uint64_t> lastApplyMs;
    extern std::atomic<std::uint64_t> lastPlayerSneakMs;
    extern std::atomic<std::uint32_t> lastDurationApplied;
    extern RE::SpellItem* shadowOpportunistSpell;
    extern RE::SpellItem* shadowOpportunistFeedbackSpell;
    extern std::vector<RE::BGSPerk*> requiredPerks;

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
    bool CheckEffectPrerequisites();
    bool ValidateGameResources();
    DetectionRejectReason GetDetectionRejectReason(RE::Actor* self, RE::Actor* target, const bool* hasLOS, const SneakState& sneaking);
    std::uint64_t NowMs();
    bool IsOnCooldown(std::uint64_t nowMs);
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
    void ModifyEffectsDuration(std::uint32_t duration);
    void Apply() noexcept;
}
