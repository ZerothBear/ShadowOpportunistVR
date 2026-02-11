#include "PCH.h"

#include "bootstrap/Logging.h"

#include <format>
#include <memory>

namespace shadow::bootstrap
{
    namespace
    {
        std::shared_ptr<spdlog::logger> CreateLogger()
        {
            if (IsDebuggerPresent()) {
                return std::make_shared<spdlog::logger>(
                    "Global",
                    std::make_shared<spdlog::sinks::msvc_sink_mt>());
            }

            auto path = SKSE::log::log_directory();
            if (!path) {
                stl::report_and_fail("Failed to find standard logging directory"sv);
            }

            *path /= std::format("{}.log", Plugin::NAME);
            return std::make_shared<spdlog::logger>(
                "Global",
                std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true));
        }
    }

    spdlog::level::level_enum BuildDefaultLogLevel() noexcept
    {
#ifdef NDEBUG
        return spdlog::level::info;
#else
        return spdlog::level::debug;
#endif
    }

    void ConfigureLogger(const spdlog::level::level_enum a_level)
    {
        static auto logger = CreateLogger();
        logger->set_level(a_level);
        logger->flush_on(spdlog::level::trace);
        spdlog::set_default_logger(logger);
        spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%n] [%l] [%t] [%s:%#] %v");
    }
}
