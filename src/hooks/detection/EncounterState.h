#pragma once

#include <array>
#include <cstdint>

#include "RE/Skyrim.h"

namespace SO::Detection
{
    enum class EncounterFsmState : std::uint8_t
    {
        Idle       = 0,
        InCombat   = 1,
        EndPending = 2
    };

    enum class TriggerFamily : std::uint8_t
    {
        SneakDetected = 0,
        AmbushHit     = 1,
        Count
    };

    enum class TriggerReject : std::uint8_t
    {
        None               = 0,
        NotPlayer          = 1,
        NotInCombat        = 2,
        EncounterTokenUsed = 3,
        Cooldown           = 4,
        EffectActive       = 5,
        GlobalGap          = 6,
        ConditionsNotMet   = 7
    };

    enum class FsmEventId : std::uint16_t
    {
        EnterCombat      = 100,
        EndPendingStart  = 101,
        EndPendingCancel = 102,
        EncounterEnded   = 103
    };

    enum class AmbushPrecheckReject : std::uint8_t
    {
        None            = 0,
        NoAttacker      = 1,
        FrontHemisphere = 2
    };

    inline constexpr std::size_t kFamilyCount =
        static_cast<std::size_t>(TriggerFamily::Count);

    struct EncounterState
    {
        EncounterFsmState fsm = EncounterFsmState::Idle;
        std::uint64_t encounterId = 0;

        std::uint64_t endPendingSinceMs = 0;
        std::array<bool, kFamilyCount>         tokenUsed{ false, false };
        std::array<std::uint64_t, kFamilyCount> lastProcMs{ 0, 0 };

        std::uint64_t lastAnyProcMs = 0;
    };

    struct EncounterConfig
    {
        std::uint64_t combatEndGraceMs = 5000;
        std::uint64_t globalMinGapMs   = 1200;
        std::uint64_t familyCooldownMs = 25000;
    };

    const char* ToString(TriggerFamily family) noexcept;
    const char* ToString(TriggerReject reject) noexcept;

    void UpdateEncounterFsm(
        EncounterState&        s,
        bool                   inCombatNow,
        std::uint64_t          nowMs,
        const EncounterConfig& cfg,
        bool                   debugLog);

    void ResetEncounterTokens(EncounterState& s);

    TriggerReject CanTriggerFamily(
        const EncounterState&  s,
        TriggerFamily          family,
        std::uint64_t          nowMs,
        const EncounterConfig& cfg,
        bool                   effectActive);

    void MarkFamilyTriggered(
        EncounterState& s,
        TriggerFamily   family,
        std::uint64_t   nowMs);

    TriggerReject TryTriggerAmbushReaction(
        const EncounterState&  s,
        const RE::Actor*       player,
        const RE::Actor*       attacker,
        std::uint64_t          nowMs,
        const EncounterConfig& cfg,
        bool                   effectActive,
        bool                   requireCombat,
        bool                   requireFlankGate,
        float                  maxDot,
        bool*                  bypassFsm = nullptr,
        AmbushPrecheckReject*  precheckReject = nullptr,
        float*                 attackerDot = nullptr);
}
