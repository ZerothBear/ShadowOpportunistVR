#include "PCH.h"

#include "bootstrap/PluginBootstrap.h"

#include "bootstrap/Logging.h"
#include "config/Settings.h"
#include "hooks/DetectionHooks.h"
#include "papyrus/PapyrusBindings.h"

namespace shadow::bootstrap
{
    namespace
    {
        constexpr std::size_t kTrampolineBytes = 64;

        void OnMessage(SKSE::MessagingInterface::Message* a_message)
        {
            if (a_message->type == SKSE::MessagingInterface::kDataLoaded) {
                hooks::Install();
            }
        }
    }

    bool Initialize(const SKSE::LoadInterface* a_skse)
    {
        ConfigureLogger(BuildDefaultLogLevel());

        auto* settings = config::Settings::GetSingleton();
        bool settingsLoadFailed = false;
        try {
            settings->Load();
        } catch (...) {
            settingsLoadFailed = true;
        }

        auto logLevel = BuildDefaultLogLevel();
        if (settings->debugLogging) {
            logLevel = spdlog::level::debug;
        }
        ConfigureLogger(logLevel);
        if (settingsLoadFailed) {
            logger::warn("Exception caught when loading settings; defaults will be used");
        }

        logger::info("{} v{} initializing", Plugin::NAME, Plugin::VERSION.string());
        logger::info("Log level: {}", static_cast<int>(logLevel));
        settings->LogEnvironmentAndConfigPath();

        SKSE::Init(a_skse, false);
        logger::info("SKSE initialized");

        SKSE::AllocTrampoline(kTrampolineBytes);
        logger::info("Trampoline allocated ({} bytes)", kTrampolineBytes);

        if (auto* papyrus = SKSE::GetPapyrusInterface()) {
            papyrus->Register([](RE::BSScript::IVirtualMachine* a_vm) {
                logger::info("Registering Papyrus functions...");
                const auto ok = papyrus::Register(a_vm);
                logger::info("Papyrus registration {}", ok ? "succeeded" : "failed");
                return ok;
            });
        } else {
            logger::warn("Papyrus interface not available; reload button will not work");
        }

        if (!SKSE::GetMessagingInterface()->RegisterListener(OnMessage)) {
            stl::report_and_fail("Unable to register message listener."sv);
        }
        logger::info("Message listener registered");

        return true;
    }
}
