#pragma once
#include <cstdint>
#include <string_view>
#include <vector>
namespace Features::Detail {
std::vector<uint8_t> BuildAgentModelProgram(uintptr_t pawn, uintptr_t setModel,
    std::string_view model, uintptr_t teamAddress, uint8_t team, uintptr_t healthAddress);
}
