// ReSharper disable CppUnusedIncludeDirective
#pragma once

#include "RE/Skyrim.h"
#include "REL/Relocation.h"
#include "REX/REX/Singleton.h"
#include "SKSE/SKSE.h"

#define WIN32_LEAN_AND_MEAN
#include <ClibUtil/simpleINI.hpp>
#include <chrono>
#include <shared_mutex>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/msvc_sink.h>
#include <unordered_map>
#include <windows.h>
#include <xbyak/xbyak.h>

#include "Plugin.h"

using namespace std::literals;
using namespace std::chrono_literals;

namespace logger = SKSE::log;

namespace stl
{
    using namespace SKSE::stl;

    template <typename T, std::size_t Size = 5>
    constexpr auto write_thunk_call(REL::Relocation<> a_target) noexcept
    {
        T::func = a_target.write_call<Size>(T::Thunk);
    }

    template <class T>
    [[nodiscard]] T* require_form(std::string_view pluginName, RE::FormID id, std::string_view what = {}, const std::source_location a_loc = std::source_location::current())
    {
        auto* dh = RE::TESDataHandler::GetSingleton();
        if (auto* form = dh ? dh->LookupForm<T>(id, pluginName) : nullptr) {
            return form;
        }

        report_and_fail(std::format("{} {}|0x{:06X} not found", what, pluginName, id), a_loc);
    }

    [[nodiscard]] inline bool has_all_required_perks(
        const RE::Actor* actor,
        std::span<RE::BGSPerk* const> perks) noexcept
    {
        if (perks.empty())
            return true;
        if (!actor)
            return false;

        return std::ranges::all_of(
            perks,
            [actor](RE::BGSPerk* perk) { return actor->HasPerk(perk); });
    }
}

#define DLLEXPORT __declspec(dllexport)
