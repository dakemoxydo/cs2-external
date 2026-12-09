#include "pattern_scanner.h"
#include "../process/process.h"
#include <cctype>
#include <cstring>
#include <optional>
#include <sstream>
#include <tlhelp32.h>
#include <vector>

namespace Core {

namespace {

struct ModuleInfo {
  uintptr_t base = 0;
  size_t size = 0;
};

std::optional<ModuleInfo> GetRemoteModuleInfo(const std::wstring &moduleName) {
  HANDLE snapshot =
      CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32,
                               Process::GetProcessId());
  if (snapshot == INVALID_HANDLE_VALUE) {
    return std::nullopt;
  }

  MODULEENTRY32W entry{};
  entry.dwSize = sizeof(entry);
  if (Module32FirstW(snapshot, &entry)) {
    do {
      if (!_wcsicmp(entry.szModule, moduleName.c_str())) {
        CloseHandle(snapshot);
        return ModuleInfo{reinterpret_cast<uintptr_t>(entry.modBaseAddr),
                          static_cast<size_t>(entry.modBaseSize)};
      }
    } while (Module32NextW(snapshot, &entry));
  }

  CloseHandle(snapshot);
  return std::nullopt;
}

// Returns parsed byte value (0-255) or -1 for wildcards. Returns -2 when the
// token is not a valid hex byte so callers can reject malformed signatures
// instead of throwing out of std::stoi.
int ParseSignatureToken(const std::string &token) {
  if (token == "?" || token == "??") {
    return -1;
  }
  if (token.empty() || token.size() > 2) {
    return -2;
  }
  int value = 0;
  for (const char raw : token) {
    const char ch = static_cast<char>(
        std::toupper(static_cast<unsigned char>(raw)));
    int digit;
    if (ch >= '0' && ch <= '9') {
      digit = ch - '0';
    } else if (ch >= 'A' && ch <= 'F') {
      digit = ch - 'A' + 10;
    } else {
      return -2;
    }
    value = value * 16 + digit;
  }
  return value;
}

bool IsInvalidToken(int token) {
  return token == -2;
}

} // namespace

uintptr_t PatternScanner::FindPattern(const std::wstring &moduleName,
                                       const std::string &signature) {
  const auto moduleInfo = GetRemoteModuleInfo(moduleName);
  if (!moduleInfo.has_value() || moduleInfo->base == 0 || moduleInfo->size == 0) {
    return 0;
  }

  // Tokenize and validate up front so malformed signatures cannot throw.
  std::vector<int> pattern;
  {
    std::istringstream stream(signature);
    std::string token;
    while (stream >> token) {
      const int value = ParseSignatureToken(token);
      if (IsInvalidToken(value)) {
        return 0;
      }
      pattern.push_back(value);
    }
  }
  if (pattern.empty() || pattern.size() > moduleInfo->size) {
    return 0;
  }

  std::vector<uint8_t> buffer(moduleInfo->size);
  // Read the module in chunks instead of one giant NtReadVirtualMemory.
  // Large single reads frequently return STATUS_PARTIAL_COPY (or are reported
  // as partial) when they span invalid/guard pages, which would make the whole
  // scan fail even though the pattern is present. Reading in pages lets the
  // rest of the module stay scannable; a chunk that can't be read is tracked
  // as invalid so matches cannot start inside it (a zeroed chunk would false
  // positive on patterns containing 00 bytes).
  constexpr size_t kChunkSize = 256 * 1024;
  std::vector<bool> chunkValid((moduleInfo->size + kChunkSize - 1) / kChunkSize,
                               false);
  uint8_t *cursor = buffer.data();
  size_t remaining = moduleInfo->size;
  uintptr_t curBase = moduleInfo->base;
  size_t chunkIndex = 0;
  while (remaining > 0) {
    const size_t chunk = (std::min)(remaining, kChunkSize);
    if (Process::NtRead(reinterpret_cast<void *>(curBase), cursor, chunk) == 0) {
      chunkValid[chunkIndex] = true;
    } else {
      std::memset(cursor, 0, chunk);
    }
    cursor += chunk;
    curBase += chunk;
    remaining -= chunk;
    ++chunkIndex;
  }

  const size_t last = buffer.size() - pattern.size();
  for (size_t i = 0; i <= last; ++i) {
    // Reject matches that cross into or out of an unreadable chunk.
    const size_t firstChunk = i / kChunkSize;
    const size_t lastChunk = (i + pattern.size() - 1) / kChunkSize;
    bool spanValid = true;
    for (size_t c = firstChunk; c <= lastChunk; ++c) {
      if (!chunkValid[c]) {
        spanValid = false;
        break;
      }
    }
    if (!spanValid) {
      continue;
    }

    bool matched = true;
    for (size_t j = 0; j < pattern.size(); ++j) {
      if (pattern[j] != -1 && buffer[i + j] != static_cast<uint8_t>(pattern[j])) {
        matched = false;
        break;
      }
    }

    if (matched) {
      return moduleInfo->base + i;
    }
  }

  return 0;
}

} // namespace Core
