#include "agent_model_program.h"
#include "cosmetic_catalog.h"
#include <array>
#include <cstring>

namespace Features::Detail {
std::vector<uint8_t> BuildAgentModelProgram(uintptr_t pawn, uintptr_t setModel,
    std::string_view model, uintptr_t teamAddress, uint8_t team, uintptr_t healthAddress) {
  const auto addressValid = [](uintptr_t p) { return p >= 0x10000 && p <= 0x00007FFFFFFFFFF0; };
  if (!addressValid(pawn) || !addressValid(setModel) || !addressValid(teamAddress) ||
      !addressValid(healthAddress) || (team != 2 && team != 3) || !ValidAgentModel(model)) return {};
  std::vector<uint8_t> code;
  const auto emit = [&](std::initializer_list<uint8_t> bytes) { code.insert(code.end(), bytes); };
  const auto value = [&]<typename T>(T number) {
    const auto *p = reinterpret_cast<const uint8_t *>(&number); code.insert(code.end(), p, p + sizeof(number));
  };
  const auto mov = [&](uint8_t reg, uintptr_t pointer) { emit({0x48, reg}); value(uint64_t(pointer)); };
  emit({0x48,0x83,0xEC,0x28});
  mov(0xB8,teamAddress); emit({0x80,0x38,team,0x0F,0x85});
  const auto wrongTeam = code.size(); value(int32_t(0));
  mov(0xB8,healthAddress); emit({0x83,0x38,0,0x0F,0x8E});
  const auto dead = code.size(); value(int32_t(0));
  mov(0xB9,pawn); emit({0x48,0x8D,0x15});
  const auto pathReference = code.size(); value(int32_t(0));
  mov(0xB8,setModel); emit({0xFF,0xD0,0x31,0xC0,0x48,0x83,0xC4,0x28,0xC3});
  const auto invalid = code.size(); emit({0xB8,0x01,0,0,0,0x48,0x83,0xC4,0x28,0xC3});
  const auto path = code.size(); code.insert(code.end(), model.begin(), model.end()); code.push_back(0);
  for (const auto offset : {wrongTeam, dead}) {
    const auto distance = static_cast<int32_t>(invalid - offset - 4); std::memcpy(code.data() + offset, &distance, 4);
  }
  const auto distance = static_cast<int32_t>(path - pathReference - 4); std::memcpy(code.data() + pathReference, &distance, 4);
  return code;
}
}
