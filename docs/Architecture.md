# Shadow Opportunist VR Architecture

## Goals
- Keep SKSE plugin lifecycle deterministic and easy to audit.
- Separate bootstrap, Papyrus bindings, hooks, and config concerns.
- Standardize naming and file layout so new features have a fixed insertion point.

## Module Layout
- `src/bootstrap`: process startup and logging (`PluginBootstrap`, `Logging`).
- `src/papyrus`: Papyrus registration and externally callable script functions.
- `src/hooks`: runtime hooks and game-side behavior (`DetectionHooks`).
- `src/hooks/detection`: detection hook internals split by concern.
- `src/hooks/detection/DetectionShared.cpp`: gating/state/logging helpers.
- `src/hooks/detection/DetectionInstall.cpp`: install/reload plumbing.
- `src/hooks/detection/DetectionRuntime.cpp`: apply/thunk runtime path.
- `src/config`: settings parsing and config path resolution (`Settings`).
- `src/XSEPlugin.cpp`: thin entrypoint only.

## Naming Conventions
- Namespace root: `shadow::<module>`.
- Types: `PascalCase`.
- Functions: `PascalCase`.
- Internal constants: `kConstantName`.
- Hook thunk classes: `<Domain>Hook` (example: `DetectionCalculationHook`).

## Lifecycle Contract
1. `SKSEPluginLoad` calls `shadow::bootstrap::Initialize`.
2. Logging is configured before loading settings.
3. Settings are loaded once during bootstrap.
4. Papyrus functions are registered.
5. SKSE message listener installs hooks on `kDataLoaded`.

## Extension Rules
- New Papyrus functions go in `src/papyrus`.
- New relocation hooks go in `src/hooks` with callsite validation before patching.
- New INI settings are added through `shadow::config::Settings`.
- Avoid adding gameplay logic in `XSEPlugin.cpp`; keep it as entrypoint wiring.

## Compatibility Shims
- `src/Hooks.h` and `src/Settings.h` are retained as legacy include shims.
- New code should include `hooks/DetectionHooks.h` and `config/Settings.h` directly.
