#include "knife_model_program.h"
#include <array>
#include <cstring>

namespace Features::Detail {
// This is a fixed, game-specific model operation, not a general remote-call API.
// Win64 entry: RSP mod 16 = 8; reserve 32-byte shadow space plus alignment.
std::vector<uint8_t> BuildButterflyModelProgram(const KnifeCandidate &c,
    uintptr_t setModel, uintptr_t updateSubclass, uint16_t targetDefinition) {
  const uint32_t targetSubclass = KnifeSubclass(targetDefinition);
  if (!setModel || !updateSubclass || !c.subclassAddress ||
      !targetSubclass || !CompatibleKnifeSubclass(c.definition,c.subclassToken)) return {};
  std::vector<uint8_t> code;
  const auto emit = [&](std::initializer_list<uint8_t> bytes) { code.insert(code.end(), bytes); };
  const auto value = [&]<typename T>(T v) {
    const auto *p = reinterpret_cast<const uint8_t *>(&v);
    code.insert(code.end(), p, p + sizeof(v));
  };
  const auto address = [&](uint8_t reg, uintptr_t v) { emit({0x48,reg}); value(uint64_t(v)); };
  struct Branch { size_t displacement; int label; };
  std::vector<Branch> branches;
  std::array<size_t, 5> labels{}; // guard, missing static data, missing path, post-call change, exit
  const auto branch = [&](uint8_t opcode, int label) {
    if (opcode == 0xE9) emit({opcode}); else emit({0x0F,opcode});
    branches.push_back({code.size(),label}); value(int32_t(0));
  };
  emit({0x48,0x83,0xEC,0x28});
  address(0xB8,c.identity); emit({0x81,0x78,0x10}); value(c.handle); branch(0x85,0);
  address(0xB9,c.weapon); emit({0x48,0x39,0x08}); branch(0x85,0);
  address(0xB8,c.slot); emit({0x81,0x38}); value(c.handle); branch(0x85,0);
  address(0xB8,c.activeAddress); emit({0x81,0x38}); value(c.handle); branch(0x84,0);
  emit({0x83,0x38,0x00}); branch(0x84,0);
  emit({0x83,0x38,0xFF}); branch(0x84,0);
  address(0xB8,c.subclassAddress); emit({0x81,0x38}); value(c.subclassToken); branch(0x85,0);
  address(0xB8,c.definitionAddress); emit({0x66,0x81,0x38}); value(c.definition); branch(0x85,0);
  emit({0x66,0xC7,0x00}); value(targetDefinition);
  address(0xB8,c.subclassAddress); emit({0xC7,0x00}); value(targetSubclass);
  const auto validateAfter = [&] {
    // Engine calls can change identity or equipment. Do not continue a stale item.
    address(0xB8,c.identity); emit({0x81,0x78,0x10}); value(c.handle); branch(0x85,3);
    address(0xB9,c.weapon); emit({0x48,0x39,0x08}); branch(0x85,3);
    address(0xB8,c.slot); emit({0x81,0x38}); value(c.handle); branch(0x85,3);
    address(0xB8,c.activeAddress); emit({0x81,0x38}); value(c.handle); branch(0x84,3);
    emit({0x83,0x38,0x00}); branch(0x84,3);
    emit({0x83,0x38,0xFF}); branch(0x84,3);
    address(0xB8,c.definitionAddress); emit({0x66,0x81,0x38}); value(targetDefinition); branch(0x85,3);
    address(0xB8,c.subclassAddress); emit({0x81,0x38}); value(targetSubclass); branch(0x85,3);
  };
  address(0xB9,c.item); emit({0x48,0x8B,0x01,0x48,0x85,0xC0}); branch(0x84,1);
  emit({0xFF,0x90}); value(int32_t(16 * 8)); // Reference C_EconItemView::GetStaticData.
  emit({0x48,0x85,0xC0}); branch(0x84,1);
  emit({0x48,0x8B,0xC8,0x48,0x8B,0x01,0x48,0x85,0xC0}); branch(0x84,2);
  emit({0xFF,0x50,7 * 8,0x48,0x85,0xC0}); branch(0x84,2); // Reference definition model path.
  emit({0x48,0x8B,0xD0}); address(0xB9,c.weapon); address(0xB8,setModel); emit({0xFF,0xD0});
  validateAfter();
  // OnSubclassIDChanged compares the weapon's current model with the HUD
  // model. SetModel must precede that notification for a mismatch to be seen.
  address(0xB9,c.weapon); address(0xB8,updateSubclass); emit({0xFF,0xD0});
  validateAfter();
  emit({0x31,0xC0}); branch(0xE9,4);
  for (int label = 0; label < 4; ++label) {
    labels[label] = code.size(); emit({0xB8}); value(uint32_t(label + 1)); branch(0xE9,4);
  }
  labels[4] = code.size(); emit({0x48,0x83,0xC4,0x28,0xC3});
  for (const auto &b : branches) {
    const auto relative = int32_t(labels[b.label] - (b.displacement + sizeof(int32_t)));
    std::memcpy(code.data() + b.displacement, &relative, sizeof(relative));
  }
  return code;
}
} // namespace Features::Detail
