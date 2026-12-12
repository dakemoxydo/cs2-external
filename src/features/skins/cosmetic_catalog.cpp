#include "cosmetic_catalog.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <unordered_set>
#include <unordered_map>
#include <windows.h>

namespace Features {
std::string CosmeticSearchText(std::string text) {
  for (char &ch : text) if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
  return text;
}
bool ValidAgentModel(std::string_view model) {
  return model.size() < 240 && model.starts_with("agents/models/") && model.ends_with(".vmdl") &&
      model.find("..") == std::string_view::npos &&
      std::ranges::all_of(model, [](unsigned char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '/' || ch == '_' || ch == '.';
      });
}
bool CosmeticCatalog::Load(const std::filesystem::path &path) {
  try {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size > 8 * 1024 * 1024) throw std::runtime_error("Catalog missing or larger than 8 MiB");
    std::ifstream stream(path);
    const auto json = nlohmann::json::parse(stream);
    if (!json.is_object() || json.at("version") != 2 || !json.at("entries").is_array() ||
        json.at("entries").size() > 20000) throw std::runtime_error("Unsupported cosmetic catalog");
    std::vector<CosmeticItem> result;
    std::unordered_set<std::string> ids;
    std::unordered_map<uint64_t,bool> geometry;
    for (const auto &row : json.at("entries")) {
      CosmeticItem item;
      item.id = row.at("id").get<std::string>(); item.name = row.at("name").get<std::string>();
      item.weapon = row.at("weapon").get<std::string>(); item.category = row.at("category").get<std::string>();
      item.group = row.at("group").get<std::string>(); item.rarity = row.at("rarity").get<std::string>();
      item.color = row.at("color").get<std::string>(); item.collection = row.at("collection").get<std::string>();
      item.model = row.at("model").get<std::string>();
      const auto integer = [&](const char *key, int max) {
        const auto &v = row.at(key);
        if (!v.is_number_integer() || v.get<int64_t>() < 0 || v.get<uint64_t>() > static_cast<uint64_t>(max))
          throw std::runtime_error("Invalid catalog integer");
        return v.get<int>();
      };
      item.definition = integer("definition", 65535); item.paint = integer("paint", 1000000); item.team = integer("team", 3);
      item.minWear = row.at("min_wear").get<float>(); item.maxWear = row.at("max_wear").get<float>();
      item.statTrak = row.at("stattrak").get<bool>();
      item.legacyModel = row.at("legacy_model").get<bool>();
      const auto key=(uint64_t(item.definition)<<32)|uint32_t(item.paint);
      const auto [existing,inserted]=geometry.emplace(key,item.legacyModel);
      if (!inserted && existing->second!=item.legacyModel)
        throw std::runtime_error("Conflicting finish geometry metadata");
      if (item.id.empty() || item.id.size() > 64 || !std::ranges::all_of(item.id, [](unsigned char ch) {
          return std::isalnum(ch) || ch == '-' || ch == '_'; }) || !ids.insert(item.id).second ||
          item.name.empty() || item.name.size() > 256 || item.weapon.size() > 96 || item.collection.size() > 256 ||
          item.color.size() != 7 || item.color[0] != '#' ||
          !std::ranges::all_of(std::string_view(item.color).substr(1), [](unsigned char ch) { return std::isxdigit(ch); }) ||
          !std::isfinite(item.minWear) || !std::isfinite(item.maxWear) || item.minWear < 0 || item.maxWear > 1 || item.minWear > item.maxWear ||
          (item.category != "weapons" && item.category != "knives" && item.category != "agents" && item.category != "gloves") ||
          (item.category == "agents" && ((item.team != 2 && item.team != 3) || !ValidAgentModel(item.model))))
        throw std::runtime_error("Invalid cosmetic catalog entry");
      item.search = CosmeticSearchText(item.name + " " + item.weapon + " " + item.rarity + " " + item.collection);
      result.push_back(std::move(item));
    }
    const auto imported = json.at("imported_at").get<std::string>();
    items_ = std::move(result); importedAt_ = imported; error_.clear(); return true;
  } catch (const std::exception &error) { items_.clear(); error_ = error.what(); return false; }
}
const CosmeticItem *CosmeticCatalog::Agent(int definition, int team) const {
  const auto found = std::ranges::find_if(items_, [&](const auto &item) {
    return item.category == "agents" && item.definition == definition && item.team == team;
  });
  return found == items_.end() ? nullptr : &*found;
}
std::optional<bool> CosmeticCatalog::LegacyModel(int definition, int paint) const {
  const auto found=std::ranges::find_if(items_,[&](const auto &item) {
    return (item.category=="weapons" || item.category=="knives") && item.definition==definition && item.paint==paint;
  });
  if (found!=items_.end()) return found->legacyModel;
  // An explicit Original reset uses the current firearm body. Unknown painted
  // finishes remain unavailable rather than guessing their UV layout.
  if (!paint && std::ranges::any_of(items_,[&](const auto &item) {
    return item.category=="weapons" && item.definition==definition;
  })) return false;
  return std::nullopt;
}
std::filesystem::path CosmeticAssetDirectory() {
  wchar_t executable[32768]{};
  const auto length = GetModuleFileNameW(nullptr, executable, static_cast<DWORD>(std::size(executable)));
  return length && length < std::size(executable) ? std::filesystem::path(executable).parent_path() / "assets/cosmetics" : std::filesystem::path{};
}
const CosmeticCatalog &GetCosmeticCatalog() {
  static const auto catalog = [] { CosmeticCatalog value; value.Load(CosmeticAssetDirectory() / "catalog.json"); return value; }();
  return catalog;
}
}
