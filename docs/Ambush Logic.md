### Instruction for VS Code Agent

Implement a lightweight encounter FSM and per-trigger-family tokens for Shadow Opportunist VR.

#### Objectives

1. Track combat encounter lifecycle with robust end-grace handling.
2. Support **two independent one-shot tokens per encounter**:

   * `SneakDetected`
   * `AmbushHit`
3. Keep existing cooldown/effect-active gates, but add:

   * per-family token gate
   * optional per-family cooldown
   * global anti-chain minimum gap
4. Add structured debug logging with stable IDs.

---

### Files to create/update

#### 1) Create `EncounterState.h`

Define:

```cpp
#pragma once
#include <array>
#include <cstdint>

namespace SO::Detection
{
    enum class EncounterFsmState : uint8_t
    {
        Idle = 0,
        InCombat = 1,
        EndPending = 2
    };

    enum class TriggerFamily : uint8_t
    {
        SneakDetected = 0,
        AmbushHit = 1,
        Count
    };

    enum class TriggerReject : uint8_t
    {
        None = 0,
        NotPlayer = 1,
        NotInCombat = 2,
        EncounterTokenUsed = 3,
        Cooldown = 4,
        EffectActive = 5,
        GlobalGap = 6,
        ConditionsNotMet = 7
    };

    enum class FsmEventId : uint16_t
    {
        EnterCombat = 100,
        EndPendingStart = 101,
        EndPendingCancel = 102,
        EncounterEnded = 103
    };

    struct EncounterState
    {
        EncounterFsmState fsm = EncounterFsmState::Idle;
        uint64_t encounterId = 0;

        uint64_t endPendingSinceMs = 0;
        std::array<bool, static_cast<size_t>(TriggerFamily::Count)> tokenUsed{ false, false };
        std::array<uint64_t, static_cast<size_t>(TriggerFamily::Count)> lastProcMs{ 0, 0 };

        uint64_t lastAnyProcMs = 0;
    };

    struct EncounterConfig
    {
        uint64_t combatEndGraceMs = 8000;   // robust end detection
        uint64_t globalMinGapMs = 1200;     // prevent chain double-proc across families
        uint64_t familyCooldownMs = 25000;  // optional; keep configurable
    };
}
```

---

#### 2) Create `EncounterState.cpp`

Implement:

1. `void UpdateEncounterFsm(EncounterState& s, bool inCombatNow, uint64_t nowMs, const EncounterConfig& cfg, /*logger*/);`
2. `bool IsInActiveEncounter(const EncounterState& s);`
3. `void ResetEncounterTokens(EncounterState& s);`
4. `bool CanTriggerFamily(const EncounterState& s, TriggerFamily family, uint64_t nowMs, const EncounterConfig& cfg, bool effectActive, TriggerReject& outReject);`
5. `void MarkFamilyTriggered(EncounterState& s, TriggerFamily family, uint64_t nowMs);`

Required behavior:

* FSM transitions:

  * `Idle -> InCombat` when `inCombatNow=true`: increment `encounterId`, clear tokens, clear endPending.
  * `InCombat -> EndPending` when `inCombatNow=false`: set `endPendingSinceMs=nowMs`.
  * `EndPending -> InCombat` when `inCombatNow=true`: cancel pending end (same encounter).
  * `EndPending -> Idle` only if continuously out of combat for `combatEndGraceMs`: clear tokens/endPending.
* `CanTriggerFamily` order:

  1. reject `NotInCombat` unless FSM is `InCombat`
  2. reject `EncounterTokenUsed` if family token set
  3. reject `Cooldown` if `nowMs - lastProcMs[family] < familyCooldownMs`
  4. reject `EffectActive` if active
  5. reject `GlobalGap` if `nowMs - lastAnyProcMs < globalMinGapMs`
  6. else pass with `None`
* `MarkFamilyTriggered`: set token, set family timestamp, set `lastAnyProcMs`.

---

#### 3) Integrate in detection runtime path (`DetectionRuntime.cpp`)

At detection evaluation point:

1. Call `UpdateEncounterFsm(...)` each relevant tick for player.
2. For existing sneak-detected trigger path, call:

   * `CanTriggerFamily(..., TriggerFamily::SneakDetected, ...)`
3. If pass and conditions met:

   * queue/apply effect
   * call `MarkFamilyTriggered(..., SneakDetected, nowMs)`

Do **not** remove existing reject/cooldown checks yet; merge carefully so behavior is additive and safe.

---

#### 4) Prepare ambush path hook point (no full implementation yet)

Add a function stub in appropriate runtime module:

```cpp
bool TryTriggerAmbushReaction(/*player, attacker, hit data, nowMs*/);
```

Inside stub:

* call FSM update if needed
* call `CanTriggerFamily(..., TriggerFamily::AmbushHit, ...)`
* return false for now with `ConditionsNotMet` unless fully wired

Goal: compile-safe scaffolding for later hit-event integration.

---

#### 5) Logging

Add structured logs:

* FSM transitions with IDs `100..103`, encounterId, timestamps
* Trigger attempts:

  * family id (0/1)
  * encounterId
  * reject id
* Successful trigger:

  * family id
  * encounterId
  * nowMs

Keep logs lightweight (no expensive formatting in hot loops unless debug flag enabled).

---

### Constraints / quality bar

* No allocations in hot detection paths.
* Thread-safe handling of shared state (use existing synchronization style in project).
* Keep existing behavior for non-player/non-combat paths.
* Build must compile cleanly with current project settings.
* Avoid changing relocation/hook install code unless required for compile.

---

### Acceptance tests (must pass)

1. Enter combat, trigger `SneakDetected` once, do not retrigger again in same fight after cooldown.
2. In same fight, still allow one `AmbushHit` trigger.
3. Brief combat flicker (< end grace) must **not** reset tokens.
4. Out of combat for > end grace resets both tokens for next encounter.
5. Logs show correct FSM transitions and reject reasons.


### 


Here’s a practical **combat-session transition table** you can use directly, with explicit **state IDs**, **token behavior**, and **reset conditions**.

I’ll define IDs so they’re stable and easy to log.

---

## Canonical state IDs

Use an encounter FSM with these IDs:

* **0 = Idle** (not in combat, no active encounter)
* **1 = InCombat** (active encounter)
* **2 = EndPending** (combat dropped, waiting grace window)

And trigger-family token IDs:

* **0 = SneakDetected**
* **1 = AmbushHit**

Optional reject IDs (for logging consistency):

* **0 = None**
* **1 = NotPlayer**
* **2 = NotInCombat**
* **3 = EncounterTokenUsed**
* **4 = Cooldown**
* **5 = EffectActive**
* **6 = GlobalGap**
* **7 = ConditionsNotMet**

---

## Inputs/guards used by FSM

* `inCombatNow` = `player->IsInCombat()`
* `nowMs`
* `combatEndGraceMs` (recommended 8000 ms)
* `endPendingSinceMs` (0 if not pending)

Per-encounter data:

* `encounterId` (uint64 increment on new encounter start)
* `tokenUsed[2]` (`[SneakDetected, AmbushHit]`)
* `lastProcMs[2]` (optional per-family cooldown)
* `lastAnyProcMs` (global anti-chain guard)

---

## Transition table (with IDs)

| Current State ID | Condition                                                                    | Next State ID | Actions                                                                              |
| ---------------- | ---------------------------------------------------------------------------- | ------------: | ------------------------------------------------------------------------------------ |
| 0 Idle           | `inCombatNow == true`                                                        |    1 InCombat | `encounterId++`; `tokenUsed[*]=false`; `endPendingSinceMs=0`; log `FSM_ENTER_COMBAT` |
| 0 Idle           | `inCombatNow == false`                                                       |        0 Idle | No-op                                                                                |
| 1 InCombat       | `inCombatNow == true`                                                        |    1 InCombat | No-op (normal combat loop)                                                           |
| 1 InCombat       | `inCombatNow == false`                                                       |  2 EndPending | `endPendingSinceMs=nowMs`; log `FSM_END_PENDING_START`                               |
| 2 EndPending     | `inCombatNow == true`                                                        |    1 InCombat | `endPendingSinceMs=0`; log `FSM_END_PENDING_CANCEL` (same encounter continues)       |
| 2 EndPending     | `inCombatNow == false` and `(nowMs - endPendingSinceMs) < combatEndGraceMs`  |  2 EndPending | Wait                                                                                 |
| 2 EndPending     | `inCombatNow == false` and `(nowMs - endPendingSinceMs) >= combatEndGraceMs` |        0 Idle | `tokenUsed[*]=false`; `endPendingSinceMs=0`; log `FSM_ENCOUNTER_ENDED`               |

This is the robust version of your old immediate reset logic.

---

## Trigger decision table (per family token)

For a candidate trigger family `f` (`0` or `1`), evaluate in this order:

| Check                                                           | If true |            Reject ID |
| --------------------------------------------------------------- | ------- | -------------------: |
| FSM state is not `1 InCombat`                                   | reject  |        2 NotInCombat |
| `tokenUsed[f] == true`                                          | reject  | 3 EncounterTokenUsed |
| cooldown not ready (`nowMs - lastProcMs[f] < familyCooldownMs`) | reject  |           4 Cooldown |
| effect already active                                           | reject  |       5 EffectActive |
| global gap not ready (`nowMs - lastAnyProcMs < globalGapMs`)    | reject  |          6 GlobalGap |
| family-specific conditions fail                                 | reject  |   7 ConditionsNotMet |
| otherwise                                                       | trigger |               0 None |

On successful trigger:

* `tokenUsed[f] = true`
* `lastProcMs[f] = nowMs`
* `lastAnyProcMs = nowMs`
* cast/apply effect
* log: `TRIGGER_OK family=f encounterId=...`

---

## Family behavior (your exact requirement)

* `SneakDetected` can trigger once per encounter (`tokenUsed[0]`)
* `AmbushHit` can also trigger once per encounter (`tokenUsed[1]`)
* So in one long fight, both can fire once each (in any order)

That matches your wolves-flank scenario perfectly.

---

## Suggested constants (good defaults)

* `combatEndGraceMs = 8000`
* `globalGapMs = 1000–1500`
* `familyCooldownMs = 25000` (optional if tokens already enforce once/encounter)
* spell duration around 2–5s depending effect strength

---

## Logging IDs you can copy-paste into docs

### FSM Event IDs

* `100 = FSM_ENTER_COMBAT`
* `101 = FSM_END_PENDING_START`
* `102 = FSM_END_PENDING_CANCEL`
* `103 = FSM_ENCOUNTER_ENDED`

### Trigger Family IDs

* `0 = SneakDetected`
* `1 = AmbushHit`

### Reject IDs

* as listed above (`0..7`)

---

If you want, I can next give you a compact C++ enum block + one `UpdateEncounterFSM()` and `CanTriggerFamily()` implementation skeleton that matches this table exactly.
