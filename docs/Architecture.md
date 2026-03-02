# Shadow Opportunist VR Architecture

## Goals
- Keep plugin startup, hooks, and settings behavior deterministic and auditable.
- Share one gating/apply pipeline across active trigger sources.
- Keep Papyrus responsibilities thin: event forwarding and MCM actions only.

## High-Level Runtime Flow
1. `SKSEPluginLoad` enters `shadow::bootstrap::Initialize`.
2. Logger is initialized, settings are loaded, and Papyrus natives are registered.
3. On `SKSE::MessagingInterface::kDataLoaded`, `shadow::hooks::Install()` runs.
4. Hook install resolves forms/perks, patches `CalculateDetection`, and installs the ambush hit-event sink.
5. Runtime trigger paths enqueue `detail::Apply(TriggerFamily)` on the SKSE task interface.

## Trigger Paths
### Path A: Relocation Hook (Detection Calculation) - `SneakDetected` family
- Implemented by `DetectionCalculationHook::Thunk` in `src/hooks/detection/DetectionRuntime.cpp`.
- Runs after the original detection function and evaluates score/spotted state.
- Applies when score threshold is met, or when `bTriggerOnSpotted` is enabled and spotted is true.
- Uses shared gating (`GetDetectionRejectReason`) and encounter FSM token gate (`CanTriggerFamily`).
- On each tick for the player target, calls `UpdateEncounterFsm` to track combat lifecycle.
- On successful gate pass, calls `MarkFamilyTriggered` for `SneakDetected` before queueing apply.
- Queued apply uses `TriggerFamily::SneakDetected` and routes to the `Shadow Opportunist` spell pair.

### Path B: Hit Event Sink - `AmbushHit` family
- Implemented by `SO::Ambush::HitEventSink` in `src/hooks/ambush/AmbushHitEvents.cpp`.
- Sink listens to `RE::TESHitEvent` and only continues when `target` resolves to player.
- Requires an attacker actor from hit `cause`; trap/hazard hits with no actor cause are rejected.
- Optional precheck gate rejects front-hemisphere attackers using dot test `dot(playerForward, attackerDir) <= fAmbushMaxDot`.
- When `bAmbushRequireFlankGate=false`, this dot precheck is skipped.
- Updates encounter FSM, applies cooldown/FSM gate via `TryTriggerAmbushReaction`, and uses the independent `AmbushHit` token.
- On successful gate pass, calls `MarkFamilyTriggered` for `AmbushHit` before queueing apply.
- Queued apply uses `TriggerFamily::AmbushHit` and routes to the `Shadow Vanisher` spell pair.
- Ambush path logs per-reject counters for troubleshooting (`AmbushHit stats: ...`) including `rejectNoAttacker` and `rejectFrontHemisphere`.
- Archived alias-path notes are kept in `docs/archive/DetectionAliasPathB.md`.

## Encounter FSM and Token System
- Defined in `src/hooks/detection/EncounterState.h` and `EncounterState.cpp`.
- Three-state FSM: `Idle(0)` -> `InCombat(1)` -> `EndPending(2)`.
- `EndPending` provides a grace period (default 5s, `iCombatEndGraceMs`) before resetting tokens to prevent combat-flicker resets.
- Two independent trigger-family tokens per encounter: `SneakDetected(0)` and `AmbushHit(1)`.
- Each family can fire once per encounter (token consumed on trigger). Both can fire in the same fight.
- `CanTriggerFamily` checks (in order): FSM state, token used, per-family cooldown, effect active, global gap.
- `MarkFamilyTriggered` sets token, per-family timestamp, and global `lastAnyProcMs`.
- `ResetEncounterTokens` clears tokens but preserves `lastProcMs[]` (cooldowns persist across encounters).
- FSM transitions are logged with stable event IDs 100-103; trigger rejections with IDs 0-7.
- `effectActiveUntilMs` tracks estimated effect end time (set in `Apply()`, read by trigger paths).
- `IsOnCooldown()` is retained in both trigger paths (pre-check) and `Apply()` (defense-in-depth). Cooldown and FSM gates are additive.
- `MarkFamilyTriggered` is called only inside the `taskQueued.exchange` success branch, so tokens are not burned when a task is already in flight.
- When `bRequireCombat=false` and FSM is `Idle`, the `NotInCombat` rejection is bypassed and cooldown-only gating applies. During `EndPending`, rejection holds to protect token integrity within the encounter lifecycle.
- Ambush precheck order is: attacker present/actor -> optional flank/back dot gate -> existing encounter token/cooldown/effect/global-gap gates.

### Encounter INI settings (`[Encounter]` section)
- `iCombatEndGraceMs` (default 5000): grace period before encounter is considered ended.
- `iGlobalMinGapMs` (default 1200): minimum gap between any two trigger-family procs.
- `iFamilyCooldownMs` (default 25000): per-family cooldown, additional to one-shot token.

## Shared Gating and State
- Core helpers live in `src/hooks/detection/DetectionShared.cpp` and `DetectionShared.h`.
- Shared checks include:
  - target/player validity
  - actor dead/deleted checks
  - `bRequireCombat`, `bRequireSneaking`, `bRequireHostile`
  - `bRequireCombatTarget`, `bRequireLineOfSight`
  - `bRejectMarkedForDeletionActors`
  - `bStrictRejectDead` controls whether `IsDead()` is a hard reject
  - `bAmbushRequireFlankGate` and `fAmbushMaxDot` control AmbushHit front-hemisphere filtering
- Shared runtime state:
  - `combatThreshold`
  - `taskQueued`
  - `lastApplyMs` cooldown timestamp (safety net in `Apply()`)
  - `effectActiveUntilMs` estimated effect end timestamp
  - `g_encounterState` encounter FSM instance
  - `encounterStateMutex` protecting `g_encounterState` across detection and ambush paths
  - `lastDurationApplied` spell duration override cache
  - `lastSlowTimePercentApplied` slow-time scale override cache
  - perk cache and resolved spell forms (Opportunist + Vanisher spell pairs)
- Spell family routing:
  - `SneakDetected` -> `kShadowOpportunistSpellID` (`0x0001`) + `kShadowOpportunistFeedbackSpellID` (`0x0002`)
  - `AmbushHit` -> `kShadowVanisherSpellID` (`0x0007`) + `kShadowVanisherFeedbackSpellID` (`0x0008`)
- Decision logs include `selfDead` and `strictRejectDead`.
- When rejected as `self_dead`, extra diagnostic logging records:
  - self/target name and form ID
  - `IsDead`, `IsDeleted`, `IsMarkedForDeletion`
  - `lifeState` (when available), `currentProcess != nullptr`, `Is3DLoaded()`

## Module Layout
- `src/bootstrap`: startup, logging, SKSE lifecycle wiring.
- `src/papyrus`: native function registration.
- `src/hooks`: public hook entrypoints.
- `src/hooks/ambush/AmbushHitEvents.cpp`: `TESHitEvent` sink trigger path and ambush counters/logging.
- `src/hooks/detection/DetectionInstall.cpp`: form resolution, relocation patching, ambush sink install, reload behavior.
- `src/hooks/detection/DetectionRuntime.cpp`: detection hook thunk and family-aware apply queueing.
- `src/hooks/detection/DetectionShared.cpp`: gating, cooldown, encounter state helpers, debug decision logging.
- `src/hooks/detection/EncounterState.h/.cpp`: encounter FSM, trigger-family tokens, ambush trigger gate helper.
- `src/config`: INI/MCM setting loading and path resolution.
- `src/XSEPlugin.cpp`: thin plugin entrypoint.

## Settings and MCM Contract
- Runtime settings source is always the SKSE plugin INI:
  - `Data/SKSE/Plugins/ShadowOpportunist.ini`
- MCM does not own a separate settings INI (`Data/MCM/Settings` is not used by this mod).
- MCM value bindings use `PropertyValueBool/Int/Float` on `ShadowOpportunistMCM` script properties.
- Papyrus natives `GetIniBool/GetIniInt/GetIniFloat` and `SetIniBool/SetIniInt/SetIniFloat` read/write SKSE INI values.
- MCM schema:
  - `Skyrim/Shadow Opportunist MCM/Data/MCM/Config/ShadowOpportunistMCM/config.json`
- Family enable toggles (`General` section):
  - `bEnableShadowOpportunist`
  - `bEnableShadowVanisher`
- Family perk toggles (`General` section):
  - `bRequireOpportunistPerk` (default perk `ShadowOpportunist_Perk.esp|0x0800`)
  - `bRequireVanisherPerk` (default perk `ShadowOpportunist_Perk.esp|0x0801`)
- Effect tuning sliders (`Effects` section):
  - `iDuration`
  - `iCooldownSeconds`
  - `iSlowTimePercent` (10-100; mapped to spell magnitude as `percent / 100.0`)
- Gameplay condition toggles (`Conditions` section):
  - `bRequireSneaking`
  - `bAmbushRequireFlankGate`
  - `fAmbushMaxDot` (`0.0` = 90 deg strict, `0.2` = ~78 deg lenient)
  - `bRequireHostile`
- Reload control (`Reload` section):
  - `bReloadNow`
- Advanced/debug condition gates (`Encounter` section):
  - `bRequireCombat`, `bRequireCombatTarget`, `bRequireLineOfSight`
  - `bRejectMarkedForDeletionActors`, `bStrictRejectDead`, `bTriggerOnSpotted`
- Encounter timing gates (`Encounter` section):
  - `iCombatEndGraceMs`, `iGlobalMinGapMs`, `iFamilyCooldownMs`
- Reload action:
  - Papyrus `ReloadMod` native triggers `hooks::ReloadSettings()`.
- MCM page layout:
  - `General Settings`: general enable/perk toggles.
  - `Spell Effects and Conditions`: effects sliders, conditions, and reload toggle.
  - `Debug and Maintenance`: debug controls and encounter gates/timings.

## Threading Model
- Detection and ambush event paths may run on different engine paths/threads; effect casting is always deferred to SKSE task queue.
- `taskQueued` atomic prevents duplicate apply scheduling bursts.
- `g_encounterState` is shared between `DetectionCalculationHook::Thunk` and the ambush hit-event sink, and is protected by `encounterStateMutex`.
- `effectActiveUntilMs` is atomic: written in `Apply()` (game thread), read in trigger paths with release-acquire ordering.

## Quest/Alias Integration Contract
- One quest is sufficient.
- `ShadowOpportunistMCM` extends `MCM_ConfigBase` and provides the MCM menu and `ReloadMod` native.
- Runtime packaging requires `ShadowOpportunistMCM.pex` for MCM/settings behavior.
- Runtime packaging does not ship alias/native Path B scripts (`ShadowOpportunistDetectionAlias*`, `ShadowOpportunistNative*`).

## Extension Rules
- Add new native Papyrus functions in `src/papyrus/PapyrusBindings.cpp`.
- Keep gameplay logic in `src/hooks/detection/*` and `src/hooks/ambush/*`, not in Papyrus bindings.
- Add settings only via `shadow::config::Settings` so MCM/INI defaults remain consistent.
- Validate relocation callsites before patching.

## Compatibility Shims
- Legacy shim headers were removed from `src/` as part of publish cleanup.

