#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace Features {
struct CosmeticItem {
  std::string id, name, weapon, category, group, rarity, color, collection, model, search;
  int definition = 0, paint = 0, team = 0;
  float minWear = 0, maxWear = 1;
  bool statTrak = false;
  bool legacyModel = false;
};
class CosmeticCatalog {
public:
  bool Load(const std::filesystem::path &path);
  const std::vector<CosmeticItem> &Items() const { return items_; }
  const CosmeticItem *Agent(int definition, int team) const;
  std::optional<bool> LegacyModel(int definition, int paint) const;
  const std::string &Error() const { return error_; }
  const std::string &ImportedAt() const { return importedAt_; }
private:
  std::vector<CosmeticItem> items_;
  std::string error_, importedAt_;
};
const CosmeticCatalog &GetCosmeticCatalog();
std::filesystem::path CosmeticAssetDirectory();
std::string CosmeticSearchText(std::string text);
bool ValidAgentModel(std::string_view model);
}
