#pragma once

#include <cstdint>

#include "RE/Skyrim.h"
#include "REL/Relocation.h"
#include "REX/REX/Singleton.h"

namespace shadow::hooks
{
    void Install() noexcept;
    void ReloadSettings() noexcept;

    class DetectionCalculationHook : public REX::Singleton<DetectionCalculationHook>
    {
    public:
        static void Thunk(RE::Actor* self,
                          RE::Actor* target,
                          std::int32_t* score,
                          bool* spotted,
                          bool* hasLOS,
                          std::int32_t* reason,
                          RE::NiPoint3* lastPos,
                          std::int32_t* soundLvl,
                          std::int32_t* unk8,
                          std::int32_t* unk9) noexcept;

        inline static REL::Relocation<decltype(Thunk)> func;
    };
}
