#pragma once
#include "glove_state.h"
#include <filesystem>
#include <functional>
#include <optional>
#include <nlohmann/json.hpp>
#include <string_view>

namespace Features {
struct GloveDiagnosticContext {
  uintptr_t client = 0;
  uint32_t pid = 0, imageStamp = 0, imageSize = 0;
  uint64_t operation = 0;
  std::optional<uint64_t> creationTime;
  bool synthetic = false;
  SDK::OffsetSet offsets;
  std::function<uint32_t()> readError;
};
// Acquisition only: failed reads retain their exact stage and invalidate
// dependent observations. Model and entity-identity observations are separate.
nlohmann::json CaptureGloveDiagnostic(SkinMemory &memory, const GloveDiagnosticContext &context);
std::string GloveDiagnosticSummary(const nlohmann::json &snapshot);

// One flushed JSON object per line. Each session has a unique archive and a
// convenient latest-session file; archive files are never overwritten.
bool StartGloveDiagnostics(const std::filesystem::path &directory);
bool RecordGloveDiagnostic(std::string_view event, nlohmann::json data = nlohmann::json::object()) noexcept;
void StopGloveDiagnostics() noexcept;
} // namespace Features
