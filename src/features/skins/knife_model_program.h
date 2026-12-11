#pragma once
#include "knife_inventory.h"
#include <vector>

namespace Features::Detail {
// Data-only construction. No process access or execution is performed here.
std::vector<uint8_t> BuildButterflyModelProgram(const KnifeCandidate &candidate,
    uintptr_t setModel, uintptr_t updateSubclass, uint16_t targetDefinition = kButterflyDefinition);
}
