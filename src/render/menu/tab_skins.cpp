#include "tab_skins.h"
#include "ui_components.h"
#include "cosmetic_images.h"
#include "config/settings.h"
#include "features/skins/skins.h"
#include "features/skins/cosmetic_catalog.h"
#include <imgui_internal.h>
#include <algorithm>
#include <string>
#include <vector>

namespace Render {
namespace {
using Features::CosmeticItem;
int category = 0, group = 0, rarity = 0, sort = 0;
bool favoritesOnly = false;
char query[128]{};
std::string selected, notice;
Features::WeaponSkinConfig draft;
constexpr const char *categories[]{"weapons", "knives", "agents", "gloves"};
constexpr const char *categoryNames[]{"Weapons", "Knives", "Agents", "Gloves"};
ImVec4 RarityColor(const CosmeticItem &item) {
  const unsigned rgb = std::stoul(item.color.substr(1), nullptr, 16);
  return {((rgb >> 16) & 255) / 255.0f, ((rgb >> 8) & 255) / 255.0f, (rgb & 255) / 255.0f, 1};
}
bool Favorite(const Config::GlobalSettings &s, const CosmeticItem &item) {
  return std::ranges::find(s.skins.favorites, item.id) != s.skins.favorites.end();
}
void Select(const CosmeticItem &item, const Config::GlobalSettings &s) {
  selected = item.id;
  const int index = Features::SkinDefinitionIndex(item.definition);
  draft = index >= 0 ? s.skins.weapons[index] : Features::WeaponSkinConfig{};
  if (item.category == "gloves") draft = s.skins.gloves;
  draft.paintKit = item.paint;
  draft.wear = std::clamp(draft.wear, item.minWear, item.maxWear);
  if (!item.statTrak) draft.statTrak = -1;
  notice.clear();
}
void Image(const CosmeticItem &item, ImVec2 min, ImVec2 max) {
  const auto image = GetCosmeticImage(item.id, Features::CosmeticAssetDirectory());
  auto *draw = ImGui::GetWindowDrawList();
  if (image.texture) {
    const float w = max.x - min.x, h = max.y - min.y;
    const float width = std::min(w, h * image.aspect), height = width / image.aspect;
    const ImVec2 origin{min.x + (w - width) * 0.5f, min.y + (h - height) * 0.5f};
    draw->AddImage(image.texture, origin, {origin.x + width, origin.y + height});
  } else {
    draw->AddText({min.x + UI::Px(12), (min.y + max.y) * 0.5f},
        ImGui::GetColorU32(ImGuiCol_TextDisabled), image.missing ? "Image unavailable" : "Loading image...");
  }
}
void Ellipsis(ImDrawList &draw, const char *text, ImVec2 min, float right) {
  ImGui::RenderTextEllipsis(&draw, min, {right, min.y + UI::Px(20)}, right, text, nullptr, nullptr);
}
bool Card(const CosmeticItem &item, float width, const Config::GlobalSettings &s) {
  ImGui::PushID(item.id.c_str());
  const float height = UI::Px(158);
  const auto min = ImGui::GetCursorScreenPos();
  const ImVec2 max{min.x + width, min.y + height};
  const bool active = item.id == selected;
  const bool clicked = ImGui::Selectable("##Item", active, ImGuiSelectableFlags_None, {width, height});
  const bool hovered = ImGui::IsItemHovered();
  const bool focused = ImGui::IsItemFocused();
  auto *draw = ImGui::GetWindowDrawList();
  draw->AddRectFilled(min, max, ImGui::GetColorU32(active ? ImGuiCol_Header : hovered ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg), UI::Px(11));
  draw->AddRectFilled({min.x + UI::Px(12), max.y - UI::Px(3)}, {max.x - UI::Px(12), max.y}, ImGui::GetColorU32(RarityColor(item)), UI::Px(2));
  if (active || focused) draw->AddRect(min, max,
      ImGui::GetColorU32(active ? ImGuiCol_CheckMark : ImGuiCol_NavCursor), UI::Px(11), 0, UI::Px(1.5f));
  Image(item, {min.x + UI::Px(8), min.y + UI::Px(5)}, {max.x - UI::Px(8), min.y + UI::Px(105)});
  const auto split = item.name.find(" | ");
  const bool agent = item.category == "agents";
  const std::string name = split == std::string::npos ? item.name : agent ? item.name.substr(0, split) : item.name.substr(split + 3);
  const std::string subtitle = agent && split != std::string::npos ? item.name.substr(split + 3) : item.weapon;
  Ellipsis(*draw, name.c_str(), {min.x + UI::Px(12), min.y + UI::Px(110)}, max.x - UI::Px(12));
  Ellipsis(*draw, subtitle.c_str(), {min.x + UI::Px(12), min.y + UI::Px(133)}, max.x - UI::Px(12));
  if (Favorite(s, item)) draw->AddText({max.x - UI::Px(24), min.y + UI::Px(8)}, ImGui::GetColorU32(ImGuiCol_CheckMark), "+");
  if (hovered) ImGui::SetTooltip("%s\n%s%s%s", item.name.c_str(), item.rarity.c_str(),
      item.collection.empty() ? "" : "\n", item.collection.c_str());
  ImGui::PopID();
  return clicked;
}
void StringCombo(const char *id, int &selection, const std::vector<std::string> &values, float width) {
  selection = std::clamp(selection, 0, static_cast<int>(values.size()) - 1);
  ImGui::SetNextItemWidth(width);
  if (ImGui::BeginCombo(id, values[selection].c_str())) {
    for (size_t i = 0; i < values.size(); ++i) if (ImGui::Selectable(values[i].c_str(), selection == static_cast<int>(i))) selection = static_cast<int>(i);
    ImGui::EndCombo();
  }
}
void Detail(const CosmeticItem *item, const Config::GlobalSettings &settings) {
  if (!item) { ImGui::TextWrapped("Choose an item to see its settings."); return; }
  const auto origin = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  Image(*item, origin, {origin.x + width, origin.y + UI::Px(132)});
  ImGui::Dummy({width, UI::Px(138)});
  ImGui::TextColored(RarityColor(*item), "%s", item->rarity.c_str());
  ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(item->name.c_str()); ImGui::PopTextWrapPos();
  ImGui::Separator();
  const bool favorite = Favorite(settings, *item);
  ImGui::BeginDisabled(!favorite && settings.skins.favorites.size() >= 512);
  if (ImGui::Button(favorite ? "Remove favorite" : "Add favorite", {-1, 0})) {
    Config::MutateSettingsVoid([&](auto &s) {
      if (favorite) std::erase(s.skins.favorites, item->id);
      else s.skins.favorites.push_back(item->id);
    });
  }
  ImGui::EndDisabled();
  if (item->category == "agents") {
    const int equipped = item->team == 2 ? settings.skins.agentT : settings.skins.agentCT;
    ImGui::TextDisabled("%s", item->team == 2 ? "Terrorist loadout" : "Counter-Terrorist loadout");
    if (equipped == item->definition) ImGui::TextColored(ImGui::GetStyleColorVec4(ImGuiCol_CheckMark), "Selected for this team");
    if (ImGui::Button(item->team == 2 ? "Use for Terrorists" : "Use for Counter-Terrorists", {-1, UI::Px(36)})) {
      Config::MutateSettingsVoid([&](auto &s) {
        (item->team == 2 ? s.skins.agentT : s.skins.agentCT) = item->definition;
        s.skins.agentsEnabled = true;
      });
      notice = item->team == 2 ? "Saved for Terrorists. Applies while alive on that team."
                              : "Saved for Counter-Terrorists. Applies while alive on that team.";
      Features::Skins::Retry();
    }
    if (equipped && ImGui::Button("Clear team selection", {-1, 0})) {
      Config::MutateSettingsVoid([&](auto &s) {
        (item->team == 2 ? s.skins.agentT : s.skins.agentCT) = 0;
        if (!s.skins.agentT && !s.skins.agentCT) s.skins.agentsEnabled = false;
      });
      notice = "Team selection cleared. The current model lasts until the player is recreated.";
    }
  } else {
    const bool gloves=item->category=="gloves";
    const int configured = Features::SkinDefinitionIndex(item->definition);
    if (configured >= 0 && settings.skins.weapons[configured].paintKit == item->paint && item->paint > 0) {
      bool enabled = settings.skins.weapons[configured].enabled;
      if (ImGui::Checkbox("Enable for this weapon", &enabled)) Config::MutateSettingsVoid([&](auto &s) { s.skins.weapons[configured].enabled = enabled; });
    }
    if (item->paint > 0) {
      ImGui::TextDisabled("Wear"); ImGui::SetNextItemWidth(-1);
      ImGui::SliderFloat("##Wear", &draft.wear, item->minWear, item->maxWear, "%.4f", ImGuiSliderFlags_AlwaysClamp);
      ImGui::TextDisabled("Pattern seed"); ImGui::SetNextItemWidth(-1);
      ImGui::SliderInt("##Seed", &draft.seed, 0, 1000, "%d", ImGuiSliderFlags_AlwaysClamp);
      if (item->statTrak) {
        bool stat = draft.statTrak >= 0;
        if (ImGui::Checkbox("StatTrak", &stat)) draft.statTrak = stat ? 0 : -1;
        if (stat) { ImGui::SetNextItemWidth(-1); ImGui::InputInt("##Counter", &draft.statTrak); draft.statTrak = std::max(0, draft.statTrak); }
      }
    }
    if (ImGui::Button(gloves?"Apply gloves":item->category == "knives" ? "Equip knife & finish" : "Apply finish", {-1, UI::Px(36)})) {
      const int index = Features::SkinDefinitionIndex(item->definition);
      if (index >= 0 || gloves) {
        Config::MutateSettingsVoid([&](auto &s) {
          auto selection = draft; selection.enabled = true; selection.Normalize();
          if (gloves) {
            selection.statTrak=-1;s.skins.gloveDefinition=item->definition;s.skins.gloves=selection;return;
          }
          s.skins.weapons[index] = selection; s.skins.weapon = index;
          if (item->category == "knives") { s.skins.knifeDefinition = item->definition; s.skins.butterflyEnabled = true; }
          if (selection.enabled) s.skins.enabled = true;
        });
        Features::Skins::Retry();
        notice = gloves?"Glove finish selected. Applies while you are alive; watch the update status.":
            item->category == "knives" ? "Knife selected. Hold a gun while the model updates." : "Finish selected for owned instances of this weapon.";
      }
    }
    if (item->category == "knives") UI::HelpText("Keep a gun equipped until the model update completes.");
    if (item->paint == 0) UI::HelpText("Original finish clears custom paint through the native material update.");
  }
  if (!notice.empty()) { ImGui::Spacing(); UI::HelpText(notice.c_str()); }
  if (!item->collection.empty()) { ImGui::Spacing(); UI::HelpText(item->collection.c_str()); }
}
}
void RenderTabSkins(int subTab) {
  (void)subTab;
  const auto &catalog = Features::GetCosmeticCatalog();
  if (!catalog.Error().empty()) {
    ImGui::TextWrapped("Cosmetic catalog unavailable: %s", catalog.Error().c_str());
    UI::HelpText("Install assets/cosmetics beside the application, then restart the overlay."); return;
  }
  ImGui::PushFont(ImGui::GetIO().Fonts->Fonts[0], UI::Px(14));
  auto settings = Config::CopySettings();
  for (int i = 0; i < 4; ++i) {
    if (i) ImGui::SameLine();
    if (UI::Pill(categoryNames[i], category == i, {UI::Px(88), UI::Px(31)}) && category != i) {
      category = i; group = rarity = 0; selected.clear(); notice.clear();
    }
  }
  ImGui::Spacing();
  ImGui::SetNextItemWidth(-1);
  ImGui::InputTextWithHint("##SearchCosmetics", "Search finishes, weapons, agents or collections...", query, sizeof(query));
  std::vector<std::string> groups{"All items"}, rarities{"All rarities"};
  for (const auto &item : catalog.Items()) if (item.category == categories[category]) {
    const std::string label = category == 2 ? (item.team == 2 ? "Terrorists" : "Counter-Terrorists") : item.weapon;
    if (std::ranges::find(groups, label) == groups.end()) groups.push_back(label);
    if (std::ranges::find(rarities, item.rarity) == rarities.end()) rarities.push_back(item.rarity);
  }
  std::sort(groups.begin() + 1, groups.end()); std::sort(rarities.begin() + 1, rarities.end());
  const float available = ImGui::GetContentRegionAvail().x;
  const float filterWidth = (available - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
  StringCombo("##WeaponFilter", group, groups, filterWidth); ImGui::SameLine();
  StringCombo("##RarityFilter", rarity, rarities, filterWidth);
  ImGui::Checkbox("Favorites only", &favoritesOnly); ImGui::SameLine();
  const char *sortNames[]{"Name", "Rarity"}; ImGui::SetNextItemWidth(UI::Px(125)); ImGui::Combo("##Sort", &sort, sortNames, 2);
  const std::string search = Features::CosmeticSearchText(query);
  std::vector<const CosmeticItem *> filtered;
  const CosmeticItem *detail = nullptr;
  for (const auto &item : catalog.Items()) {
    if (item.id == selected) detail = &item;
    if (item.category != categories[category]) continue;
    const std::string label = category == 2 ? (item.team == 2 ? "Terrorists" : "Counter-Terrorists") : item.weapon;
    if ((group && label != groups[group]) || (rarity && item.rarity != rarities[rarity]) ||
        (favoritesOnly && !Favorite(settings, item)) || (!search.empty() && item.search.find(search) == std::string::npos)) continue;
    filtered.push_back(&item);
  }
  if (sort) std::stable_sort(filtered.begin(), filtered.end(), [](auto *a, auto *b) {
    const auto rank = [](const std::string &color) {
      constexpr const char *order[]{"#b0c3d9", "#5e98d9", "#4b69ff", "#8847ff", "#d32ce6", "#eb4b4b", "#e4ae39"};
      const auto found = std::find(std::begin(order), std::end(order), color);
      return static_cast<int>(found - std::begin(order));
    };
    return rank(a->color) > rank(b->color);
  });
  if (!detail && !filtered.empty()) { detail = filtered.front(); Select(*detail, settings); }
  ImGui::TextDisabled("%zu results   /   %zu catalog items", filtered.size(), catalog.Items().size());
  const float areaHeight = std::max(UI::Px(280), ImGui::GetContentRegionAvail().y - UI::Px(92));
  const bool wide = available >= UI::Px(570);
  const float detailWidth = wide ? UI::Px(238) : available;
  const float gridWidth = wide ? available - detailWidth - ImGui::GetStyle().ItemSpacing.x : available;
  if (ImGui::BeginChild("CosmeticGrid", {gridWidth, areaHeight}, ImGuiChildFlags_None)) {
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const int columns = std::max(1, static_cast<int>((gridWidth + gap) / UI::Px(174)));
    const float cardWidth = (ImGui::GetContentRegionAvail().x - (columns - 1) * gap) / columns;
    if (filtered.empty()) { ImGui::Spacing(); ImGui::TextWrapped("No matching items. Clear the search or filters to see more."); }
    ImGuiListClipper clipper; clipper.Begin(static_cast<int>((filtered.size() + columns - 1) / columns), UI::Px(158) + ImGui::GetStyle().ItemSpacing.y);
    while (clipper.Step()) for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
      for (int col = 0; col < columns; ++col) {
        const auto index = static_cast<size_t>(row * columns + col);
        if (index >= filtered.size()) break;
        if (col) ImGui::SameLine();
        if (Card(*filtered[index], cardWidth, settings)) { detail = filtered[index]; Select(*detail, settings); }
      }
    }
  }
  ImGui::EndChild();
  if (wide) ImGui::SameLine();
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
  if (ImGui::BeginChild("CosmeticDetail", {detailWidth, wide ? areaHeight : UI::Px(500)}, ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding)) Detail(detail, settings);
  ImGui::EndChild(); ImGui::PopStyleColor();
  if (ImGui::CollapsingHeader("Application & saved loadout")) {
    bool knives = settings.skins.butterflyEnabled, finishes = settings.skins.enabled, agents = settings.skins.agentsEnabled;
    bool gloves = settings.skins.gloves.enabled;
    if (ImGui::Checkbox("Knife models", &knives)) Config::MutateSettingsVoid([&](auto &s) { s.skins.butterflyEnabled = knives; });
    ImGui::SameLine();
    if (ImGui::Checkbox("Weapon finishes", &finishes)) Config::MutateSettingsVoid([&](auto &s) { s.skins.enabled = finishes; });
    ImGui::SameLine();
    if (ImGui::Checkbox("Agent models", &agents)) Config::MutateSettingsVoid([&](auto &s) { s.skins.agentsEnabled = agents; });
    if (wide) ImGui::SameLine();
    if (ImGui::Checkbox("Glove finishes", &gloves)) Config::MutateSettingsVoid([&](auto &s) { s.skins.gloves.enabled = gloves; });
    if (ImGui::Button("Retry paused update")) Features::Skins::Retry();
    if (wide) ImGui::SameLine();
    ImGui::TextDisabled("Save your loadout and favorites in Settings > Profiles.");
    UI::HelpText("Disabling stops new changes. Existing changes last until the game recreates the item or player.");
  }
  ImGui::TextWrapped("%s", Features::Skins::Status().c_str());
  ImGui::PopFont();
}
}
