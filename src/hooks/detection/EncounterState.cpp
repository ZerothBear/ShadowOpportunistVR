#include "PCH.h"

#include "hooks/detection/EncounterState.h"

#include <cmath>

namespace
{
    [[nodiscard]] bool IsAttackerFlankOrBehind(
        const RE::Actor* player,
        const RE::Actor* attacker,
        const float      maxDot,
        float*           dotOut = nullptr)
    {
        if (!player || !attacker) {
            return false;
        }

        const RE::NiPoint3 playerPos = player->GetPosition();
        const RE::NiPoint3 attackerPos = attacker->GetPosition();

        const float dx = attackerPos.x - playerPos.x;
        const float dy = attackerPos.y - playerPos.y;
        const float dz = attackerPos.z - playerPos.z;

        const float lenSq = dx * dx + dy * dy + dz * dz;
        if (lenSq < 1.0e-6F) {
            return false;
        }

        const float invLen = 1.0F / std::sqrt(lenSq);
        const float dirX = dx * invLen;
        const float dirY = dy * invLen;
        const float dirZ = dz * invLen;

        const float yaw = player->GetAngleZ();
        const float fwdX = std::sin(yaw);
        const float fwdY = std::cos(yaw);

        const float dot = (fwdX * dirX) + (fwdY * dirY) + (0.0F * dirZ);
        if (dotOut) {
            *dotOut = dot;
        }

        return dot <= maxDot;
    }
}

namespace SO::Detection
{
    const char* ToString(const TriggerFamily family) noexcept
    {
        switch (family) {
        case TriggerFamily::SneakDetected:
            return "SneakDetected";
        case TriggerFamily::AmbushHit:
            return "AmbushHit";
        case TriggerFamily::Count:
            break;
        }
        return "unknown";
    }

    const char* ToString(const TriggerReject reject) noexcept
    {
        switch (reject) {
        case TriggerReject::None:
            return "none";
        case TriggerReject::NotPlayer:
            return "not_player";
        case TriggerReject::NotInCombat:
            return "not_in_combat";
        case TriggerReject::EncounterTokenUsed:
            return "encounter_token_used";
        case TriggerReject::Cooldown:
            return "cooldown";
        case TriggerReject::EffectActive:
            return "effect_active";
        case TriggerReject::GlobalGap:
            return "global_gap";
        case TriggerReject::ConditionsNotMet:
            return "conditions_not_met";
        }
        return "unknown";
    }

    void UpdateEncounterFsm(
        EncounterState&        s,
        const bool             inCombatNow,
        const std::uint64_t    nowMs,
        const EncounterConfig& cfg,
        const bool             debugLog)
    {
        switch (s.fsm) {
        case EncounterFsmState::Idle:
            if (inCombatNow) {
                s.fsm = EncounterFsmState::InCombat;
                ++s.encounterId;
                ResetEncounterTokens(s);
                s.endPendingSinceMs = 0;
                if (debugLog) {
                    logger::debug(
                        "FSM [{}]: Idle -> InCombat, encounterId={}",
                        static_cast<std::uint16_t>(FsmEventId::EnterCombat),
                        s.encounterId);
                }
            }
            break;

        case EncounterFsmState::InCombat:
            if (!inCombatNow) {
                s.fsm = EncounterFsmState::EndPending;
                s.endPendingSinceMs = nowMs;
                if (debugLog) {
                    logger::debug(
                        "FSM [{}]: InCombat -> EndPending, encounterId={} endPendingSinceMs={}",
                        static_cast<std::uint16_t>(FsmEventId::EndPendingStart),
                        s.encounterId,
                        nowMs);
                }
            }
            break;

        case EncounterFsmState::EndPending:
            if (inCombatNow) {
                s.fsm = EncounterFsmState::InCombat;
                s.endPendingSinceMs = 0;
                if (debugLog) {
                    logger::debug(
                        "FSM [{}]: EndPending -> InCombat (same encounter), encounterId={}",
                        static_cast<std::uint16_t>(FsmEventId::EndPendingCancel),
                        s.encounterId);
                }
            } else if ((nowMs - s.endPendingSinceMs) >= cfg.combatEndGraceMs) {
                s.fsm = EncounterFsmState::Idle;
                ResetEncounterTokens(s);
                s.endPendingSinceMs = 0;
                if (debugLog) {
                    logger::debug(
                        "FSM [{}]: EndPending -> Idle (encounter ended), encounterId={}",
                        static_cast<std::uint16_t>(FsmEventId::EncounterEnded),
                        s.encounterId);
                }
            }
            break;
        }
    }

    void ResetEncounterTokens(EncounterState& s)
    {
        s.tokenUsed.fill(false);
        // Note: lastProcMs[] intentionally NOT cleared.
        // Per-family cooldowns persist across encounters to prevent
        // rapid combat-toggle exploits.
    }

    TriggerReject CanTriggerFamily(
        const EncounterState&  s,
        const TriggerFamily    family,
        const std::uint64_t    nowMs,
        const EncounterConfig& cfg,
        const bool             effectActive)
    {
        const auto idx = static_cast<std::size_t>(family);

        if (s.fsm != EncounterFsmState::InCombat) {
            return TriggerReject::NotInCombat;
        }

        if (s.tokenUsed[idx]) {
            return TriggerReject::EncounterTokenUsed;
        }

        if (s.lastProcMs[idx] != 0 &&
            (nowMs - s.lastProcMs[idx]) < cfg.familyCooldownMs) {
            return TriggerReject::Cooldown;
        }

        if (effectActive) {
            return TriggerReject::EffectActive;
        }

        if (s.lastAnyProcMs != 0 &&
            (nowMs - s.lastAnyProcMs) < cfg.globalMinGapMs) {
            return TriggerReject::GlobalGap;
        }

        return TriggerReject::None;
    }

    void MarkFamilyTriggered(
        EncounterState&     s,
        const TriggerFamily family,
        const std::uint64_t nowMs)
    {
        const auto idx = static_cast<std::size_t>(family);
        s.tokenUsed[idx]  = true;
        s.lastProcMs[idx] = nowMs;
        s.lastAnyProcMs   = nowMs;
    }

    TriggerReject TryTriggerAmbushReaction(
        const EncounterState&  s,
        const RE::Actor*       player,
        const RE::Actor*       attacker,
        const std::uint64_t    nowMs,
        const EncounterConfig& cfg,
        const bool             effectActive,
        const bool             requireCombat,
        const bool             requireFlankGate,
        const float            maxDot,
        bool*                  bypassFsm,
        AmbushPrecheckReject*  precheckReject,
        float*                 attackerDot)
    {
        if (bypassFsm) {
            *bypassFsm = false;
        }
        if (precheckReject) {
            *precheckReject = AmbushPrecheckReject::None;
        }
        if (attackerDot) {
            *attackerDot = 1.0F;
        }

        if (!player || !attacker || !attacker->Is3DLoaded()) {
            if (precheckReject) {
                *precheckReject = AmbushPrecheckReject::NoAttacker;
            }
            return TriggerReject::ConditionsNotMet;
        }

        if (requireFlankGate) {
            float flankDot = 1.0F;
            if (!IsAttackerFlankOrBehind(player, attacker, maxDot, &flankDot)) {
                if (precheckReject) {
                    *precheckReject = AmbushPrecheckReject::FrontHemisphere;
                }
                if (attackerDot) {
                    *attackerDot = flankDot;
                }
                return TriggerReject::ConditionsNotMet;
            }
            if (attackerDot) {
                *attackerDot = flankDot;
            }
        }

        const auto triggerReject = CanTriggerFamily(
            s,
            TriggerFamily::AmbushHit,
            nowMs,
            cfg,
            effectActive);

        if (triggerReject == TriggerReject::NotInCombat &&
            !requireCombat &&
            s.fsm == EncounterFsmState::Idle) {
            if (bypassFsm) {
                *bypassFsm = true;
            }
            return TriggerReject::None;
        }

        return triggerReject;
    }
}
