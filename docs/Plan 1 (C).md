Encounter FSM + Token-Based Trigger System
Context
Shadow Opportunist VR currently triggers a slow-time spell when a sneaking player is detected in combat. Gating is cooldown-only (lastApplyMs atomic + cooldownSeconds). There is no combat-session awareness: the effect can re-trigger every cooldown cycle within the same fight.

The original non-VR mod used a simple std::atomic<bool> latch (one trigger per combat session, immediate reset on combat end). We need something more robust: an encounter FSM with a grace period for combat-end detection, plus independent per-family one-shot tokens so that two trigger families (SneakDetected and AmbushHit) can each fire once per encounter without interfering.

Goal: Replace the flat cooldown gate in Thunk() with an encounter-lifecycle-aware token system, while keeping IsOnCooldown() in Apply() as a safety net. Add a compile-safe stub for future ambush-hit integration.

Files to Create
1. src/hooks/detection/EncounterState.h
Define the entire FSM type system in namespace SO::Detection:

EncounterFsmState enum: Idle(0), InCombat(1), EndPending(2)
TriggerFamily enum: SneakDetected(0), AmbushHit(1), Count
TriggerReject enum: None(0), NotPlayer(1), NotInCombat(2), EncounterTokenUsed(3), Cooldown(4), EffectActive(5), GlobalGap(6), ConditionsNotMet(7)
FsmEventId enum: EnterCombat(100), EndPendingStart(101), EndPendingCancel(102), EncounterEnded(103)
EncounterState struct: fsm, encounterId, endPendingSinceMs, tokenUsed[2], lastProcMs[2], lastAnyProcMs
EncounterConfig struct: combatEndGraceMs(8000), globalMinGapMs(1200), familyCooldownMs(25000)
Free function declarations:


const char* ToString(EncounterFsmState/TriggerFamily/TriggerReject);
void UpdateEncounterFsm(EncounterState&, bool inCombatNow, uint64_t nowMs, const EncounterConfig&, bool debugLog);
bool IsInActiveEncounter(const EncounterState&);
void ResetEncounterTokens(EncounterState&);
TriggerReject CanTriggerFamily(const EncounterState&, TriggerFamily, uint64_t nowMs, const EncounterConfig&, bool effectActive);
void MarkFamilyTriggered(EncounterState&, TriggerFamily, uint64_t nowMs);
bool TryTriggerAmbushReaction(EncounterState&, uint64_t nowMs, const EncounterConfig&, bool effectActive, bool debugLog);
Note: CanTriggerFamily returns TriggerReject directly (not bool + out-param). Callers check == TriggerReject::None.

2. src/hooks/detection/EncounterState.cpp
Implement all functions per the spec's transition table:

FSM transitions (UpdateEncounterFsm):

Current	Condition	Next	Actions
Idle	inCombatNow	InCombat	++encounterId, clear tokens, clear endPending
Idle	!inCombatNow	Idle	no-op
InCombat	inCombatNow	InCombat	no-op
InCombat	!inCombatNow	EndPending	endPendingSinceMs=nowMs
EndPending	inCombatNow	InCombat	endPendingSinceMs=0 (same encounter)
EndPending	!inCombatNow && elapsed < grace	EndPending	wait
EndPending	!inCombatNow && elapsed >= grace	Idle	clear tokens, clear endPending
Log FSM transitions with event IDs 100-103 when debugLog=true.

ResetEncounterTokens: Clear tokenUsed[] only. Do NOT clear lastProcMs[] (cooldowns persist across encounters to prevent rapid combat-toggle exploit).

CanTriggerFamily (check order per spec):

fsm != InCombat -> NotInCombat
tokenUsed[f] -> EncounterTokenUsed
nowMs - lastProcMs[f] < familyCooldownMs -> Cooldown
effectActive -> EffectActive
nowMs - lastAnyProcMs < globalMinGapMs -> GlobalGap
else -> None (pass)
MarkFamilyTriggered: set tokenUsed[f]=true, lastProcMs[f]=nowMs, lastAnyProcMs=nowMs.

TryTriggerAmbushReaction: Stub that always returns false. Log ConditionsNotMet if debugLog.

Files to Modify
3. src/config/Settings.h (line ~41, after cooldownSeconds)
Add three fields (use uint32_t for INI consistency, cast to uint64_t at usage):


std::uint32_t combatEndGraceMs{ 8000 };
std::uint32_t globalMinGapMs{ 1200 };
std::uint32_t familyCooldownMs{ 25000 };
4. src/config/Settings.cpp (after line 43, the cooldownSeconds GetValue)
Add three GetValue() calls under a new [Encounter] INI section:


GetValue(ini, combatEndGraceMs, "Encounter", "iCombatEndGraceMs",
    "; Grace period (ms) before combat session is considered ended");
GetValue(ini, globalMinGapMs, "Encounter", "iGlobalMinGapMs",
    "; Minimum gap (ms) between any two trigger family procs");
GetValue(ini, familyCooldownMs, "Encounter", "iFamilyCooldownMs",
    "; Per-family cooldown (ms), additional to one-shot token per encounter");
5. src/hooks/detection/DetectionShared.h (after line 23, the existing atomics)
Add:


#include "hooks/detection/EncounterState.h"

extern SO::Detection::EncounterState g_encounterState;
extern std::atomic<std::uint64_t> effectActiveUntilMs;

SO::Detection::EncounterConfig BuildEncounterConfig();
bool IsEffectCurrentlyActive(std::uint64_t nowMs);
6. src/hooks/detection/DetectionShared.cpp (after line 23, the existing atomic defs)
Add definitions:


SO::Detection::EncounterState g_encounterState{};
std::atomic<std::uint64_t> effectActiveUntilMs{ 0 };

SO::Detection::EncounterConfig BuildEncounterConfig() {
    const auto* s = shadow::config::Settings::GetSingleton();
    return { s->combatEndGraceMs, s->globalMinGapMs, s->familyCooldownMs };
}

bool IsEffectCurrentlyActive(std::uint64_t nowMs) {
    const auto until = effectActiveUntilMs.load(std::memory_order_acquire);
    return until != 0 && nowMs < until;
}
Note: effectActiveUntilMs is an atomic timestamp-based check rather than querying the active effect list across threads. Apply() will set it; Thunk() will read it. Conservative (doesn't detect early dispel) but safe.

7. src/hooks/detection/DetectionRuntime.cpp -- Core integration
In Thunk() (after line 107, the debug logging block, before line 109):

Insert FSM update, guarded by player check:


if (target && target->IsPlayerRef()) {
    const auto cfg = detail::BuildEncounterConfig();
    SO::Detection::UpdateEncounterFsm(
        detail::g_encounterState, target->IsInCombat(), nowMs, cfg,
        settings->debugLogging);
}
Replace lines 140-152 (the shouldApply && !onCooldown block):


if (shouldApply) {
    const auto cfg = detail::BuildEncounterConfig();
    const auto triggerReject = SO::Detection::CanTriggerFamily(
        detail::g_encounterState,
        SO::Detection::TriggerFamily::SneakDetected,
        nowMs, cfg,
        detail::IsEffectCurrentlyActive(nowMs));

    if (triggerReject != SO::Detection::TriggerReject::None) {
        if (settings->debugLogging) {
            logger::debug("Trigger rejected: family=SneakDetected encounter={} reject={}({})",
                detail::g_encounterState.encounterId,
                static_cast<uint8_t>(triggerReject),
                SO::Detection::ToString(triggerReject));
        }
        return;
    }

    SO::Detection::MarkFamilyTriggered(
        detail::g_encounterState,
        SO::Detection::TriggerFamily::SneakDetected, nowMs);

    if (!detail::taskQueued.exchange(true, std::memory_order_acq_rel)) {
        if (settings->debugLogging) {
            logger::debug("Apply queued: family=SneakDetected encounter={} score={} threshold={}",
                detail::g_encounterState.encounterId,
                score ? *score : -1, detail::combatThreshold.load());
        }
        SKSE::GetTaskInterface()->AddTask([] {
            detail::taskQueued.store(false, std::memory_order_release);
            detail::Apply();
        });
    }
}
Remove the now-unused onCooldown variable on line 109 (and its use in LogDecisionDetails call on line 130). IsOnCooldown() stays in Apply() as defense-in-depth.

In Apply() (after line 64, the lastApplyMs.store):

Add effect-active timestamp:


const auto durationMs = static_cast<uint64_t>(settings->duration) * 1000;
effectActiveUntilMs.store(nowMs + durationMs, std::memory_order_release);
8. src/hooks/detection/DetectionInstall.cpp (in ReloadSettings(), after line 143)
Add encounter config logging:


logger::info("Encounter config: graceMs={} gapMs={} familyCdMs={}",
    settings->combatEndGraceMs, settings->globalMinGapMs, settings->familyCooldownMs);
Thread Safety Analysis
EncounterState is only mutated in Thunk() (detection thread). Skyrim's DoDetectionJob processes actors sequentially, so this is single-writer. No mutex needed.
effectActiveUntilMs is an atomic written in Apply() (game thread) and read in Thunk() (detection thread) with release-acquire ordering.
lastApplyMs remains unchanged -- atomic with release-acquire, written in Apply(), read in Apply().
taskQueued remains unchanged -- atomic exchange prevents burst-fire.
Implementation Order
Create EncounterState.h + EncounterState.cpp (compiles independently)
Add settings fields to Settings.h + Settings.cpp
Add shared state to DetectionShared.h + DetectionShared.cpp
Wire FSM into DetectionRuntime.cpp (behavior change)
Add config logging to DetectionInstall.cpp
Build and verify
CMake uses GLOB_RECURSE on src/ so new files are auto-discovered. No CMakeLists.txt changes needed.

Verification
Build: cmake --build must compile cleanly with no warnings
In-game test 1: Enter combat sneaking. Slow-time triggers once. Re-sneak in same fight -- should NOT re-trigger (token consumed). Logs show EncounterTokenUsed rejection.
In-game test 2: In the same fight after SneakDetected consumed, AmbushHit path is independent (stub returns false for now, but token is unused).
In-game test 3: Brief combat flicker (<8s leave + re-enter) must NOT reset tokens. Same encounter continues.
In-game test 4: Leave combat for >8s. Logs show FSM_ENCOUNTER_ENDED (103). Next fight triggers normally (tokens reset).
Log verification: FSM event IDs 100-103 appear correctly. Trigger reject logs show family/encounter/reject details.
