#include "tab_skins.h"
#include "ui_components.h"
#include "cosmetic_images.h"
#include "../renderer/imgui_manager.h"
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
struct Filters {
  std::string group;
  std::string rarity;
  int sort = 0;
  bool favoritesOnly = false;
  char query[128]{};

  int ActiveCount() const {
    return static_cast<int>(!group.empty()) + !rarity.empty() + (sort != 0) +
           favoritesOnly + !Features::CosmeticSearchText(query).empty();
  }
};
int category = 0;
Filters categoryFilters[4];
std::string selected, notice;
Features::WeaponSkinConfig draft;
constexpr const char *categories[]{"weapons", "knives", "gloves", "agents"};
constexpr const char *categoryNames[]{"Guns", "Knives", "Gloves", "Agents"};
std::string GroupName(const CosmeticItem &item) {
  if (item.category == "agents") return item.team == 2 ? "Terrorists" : "Counter-Terrorists";
  return item.weapon;
}
ImVec4 RarityColor(const CosmeticItem &item) {
  const unsigned rgb = std::stoul(item.color.substr(1), nullptr, 16);
  return {((rgb >> 16) & 255) / 255.0f, ((rgb >> 8) & 255) / 255.0f, (rgb & 255) / 255.0f, 1};
}
bool Favorite(const Config::GlobalSettings &s, const CosmeticItem &item) {
  return std::ranges::find(s.skins.favorites, item.id) != s.skins.favorites.end();
}
bool InLoadout(const Config::GlobalSettings &s, const CosmeticItem &item) {
  if (item.category == "agents") return (item.team == 2 ? s.skins.agentT : s.skins.agentCT) == item.definition;
  if (item.category == "gloves") {
    return s.skins.gloves.enabled && s.skins.gloveDefinition == item.definition &&
           s.skins.gloves.paintKit == item.paint;
  }
  const int index = Features::SkinDefinitionIndex(item.definition);
  if (index < 0 || !s.skins.weapons[index].enabled) return false;
  if (item.category == "knives" &&
      (!s.skins.butterflyEnabled || s.skins.knifeDefinition != item.definition)) return false;
  return s.skins.enabled && s.skins.weapons[index].paintKit == item.paint;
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
bool Card(const CosmeticItem &item, float width, float height, const Config::GlobalSettings &s) {
  ImGui::PushID(item.id.c_str());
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
  Image(item, {min.x + UI::Px(8), min.y + UI::Px(5)}, {max.x - UI::Px(8), max.y - UI::Px(53)});
  const auto split = item.name.find(" | ");
  const bool agent = item.category == "agents";
  const std::string name = split == std::string::npos ? item.name : agent ? item.name.substr(0, split) : item.name.substr(split + 3);
  const std::string subtitle = agent && split != std::string::npos ? item.name.substr(split + 3) : item.weapon;
  Ellipsis(*draw, name.c_str(), {min.x + UI::Px(12), max.y - UI::Px(48)}, max.x - UI::Px(12));
  Ellipsis(*draw, subtitle.c_str(), {min.x + UI::Px(12), max.y - UI::Px(25)}, max.x - UI::Px(12));
  if (InLoadout(s, item)) draw->AddText({min.x + UI::Px(12), min.y + UI::Px(8)},
      ImGui::GetColorU32(ImGuiCol_CheckMark), "In Loadout");
  if (Favorite(s, item)) draw->AddText({max.x - UI::Px(24), min.y + UI::Px(8)}, ImGui::GetColorU32(ImGuiCol_CheckMark), "+");
  if (hovered) ImGui::SetTooltip("%s\n%s%s%s", item.name.c_str(), item.rarity.c_str(),
      item.collection.empty() ? "" : "\n", item.collection.c_str());
  ImGui::PopID();
  return clicked;
}
bool StringCombo(const char *label, std::string &selection,
                 const char *emptyLabel, const std::vector<std::string> &values) {
  ImGui::TextUnformatted(label);
  ImGui::PushID(label);
  ImGui::SetNextItemWidth(-FLT_MIN);
  bool changed = false;
  if (ImGui::BeginCombo("##Value", selection.empty() ? emptyLabel : selection.c_str())) {
    if (ImGui::Selectable(emptyLabel, selection.empty())) {
      changed = !selection.empty();
      selection.clear();
    }
    for (const auto &value : values) {
      if (ImGui::Selectable(value.c_str(), selection == value)) {
        changed = selection != value;
        selection = value;
      }
    }
    ImGui::EndCombo();
  }
  ImGui::PopID();
  return changed;
}
void Detail(const CosmeticItem &selection, const Config::GlobalSettings &settings, bool compact) {
  const auto *item = &selection;
  const auto drawTitle = [&] {
    ImGui::TextColored(RarityColor(*item), "%s", item->rarity.c_str());
    ImGui::TextWrapped("%s", item->name.c_str());
  };
  if (compact) drawTitle();
  const auto origin = ImGui::GetCursorScreenPos();
  const ImVec2 room = ImGui::GetContentRegionAvail();
  const float imageHeight = compact ? std::clamp(room.y, UI::Px(44), UI::Px(94)) : UI::Px(132);
  Image(*item, origin, {origin.x + room.x, origin.y + imageHeight});
  ImGui::Dummy({room.x, imageHeight + UI::Px(6)});
  if (!compact) drawTitle();
  ImGui::Separator();
  if (item->category != "agents" && item->paint > 0) {
    ImGui::TextDisabled("Wear");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::SliderFloat("##Wear", &draft.wear, item->minWear, item->maxWear, "%.4f", ImGuiSliderFlags_AlwaysClamp);
  }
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
    const auto &catalog = Features::GetCosmeticCatalog();
    const auto teamSlot = [&](int team, const char *label, int definition) {
      ImGui::PushID(team);
      ImGui::TextDisabled("%s", label);
      const auto *model = definition ? catalog.Agent(definition, team) : nullptr;
      if (model) ImGui::TextWrapped("%s", model->name.c_str());
      else if (definition) ImGui::TextWrapped("Saved agent #%d", definition);
      else ImGui::TextUnformatted("Default");
      if (definition && ImGui::SmallButton(team == 2 ? "Clear T" : "Clear CT")) {
        Config::MutateSettingsVoid([&](auto &s) {
          (team == 2 ? s.skins.agentT : s.skins.agentCT) = 0;
          if (!s.skins.agentT && !s.skins.agentCT) s.skins.agentsEnabled = false;
        });
        notice = "Team selection cleared. The current model lasts until the player is recreated.";
      }
      ImGui::PopID();
    };
    teamSlot(2, "T Slot", settings.skins.agentT);
    teamSlot(3, "CT Slot", settings.skins.agentCT);
  } else {
    const int configured = Features::SkinDefinitionIndex(item->definition);
    if (configured >= 0 && settings.skins.weapons[configured].paintKit == item->paint && item->paint > 0) {
      bool enabled = settings.skins.weapons[configured].enabled;
      if (ImGui::Checkbox("Enable for this weapon", &enabled)) Config::MutateSettingsVoid([&](auto &s) { s.skins.weapons[configured].enabled = enabled; });
    }
    if (item->paint > 0 && ImGui::TreeNode("Advanced Finish")) {
      ImGui::TextDisabled("Pattern seed"); ImGui::SetNextItemWidth(-1);
      ImGui::SliderInt("##Seed", &draft.seed, 0, 1000, "%d", ImGuiSliderFlags_AlwaysClamp);
      if (item->statTrak) {
        bool stat = draft.statTrak >= 0;
        if (ImGui::Checkbox("StatTrak", &stat)) draft.statTrak = stat ? 0 : -1;
        if (stat) { ImGui::SetNextItemWidth(-1); ImGui::InputInt("##Counter", &draft.statTrak); draft.statTrak = std::max(0, draft.statTrak); }
      }
      ImGui::TreePop();
    }
    if (item->category == "knives") UI::HelpText("Keep a gun equipped until the model update completes.");
    if (item->paint == 0) UI::HelpText("Original finish clears custom paint through the native material update.");
  }
  if (!notice.empty()) UI::HelpText(notice.c_str());
  if (!item->collection.empty()) UI::HelpText(item->collection.c_str());
}

void Apply(const CosmeticItem &item) {
  if (item.category == "agents") {
    Config::MutateSettingsVoid([&](auto &s) {
      (item.team == 2 ? s.skins.agentT : s.skins.agentCT) = item.definition;
      s.skins.agentsEnabled = true;
    });
    notice = item.team == 2 ? "Saved for Terrorists." : "Saved for Counter-Terrorists.";
  } else {
    const bool gloves = item.category == "gloves";
    const bool knife = item.category == "knives";
    const int index = Features::SkinDefinitionIndex(item.definition);
    if (!gloves && index < 0) return;
    auto finish = draft;
    finish.enabled = true;
    finish.Normalize();
    Config::MutateSettingsVoid([&](auto &s) {
      if (gloves) {
        finish.statTrak = -1;
        s.skins.gloveDefinition = item.definition;
        s.skins.gloves = finish;
      } else {
        s.skins.weapons[index] = finish;
        s.skins.weapon = index;
        s.skins.enabled = true;
        if (knife) {
          s.skins.knifeDefinition = item.definition;
          s.skins.butterflyEnabled = true;
        }
      }
    });
    notice = knife ? "Knife selected. Hold a gun while it updates." : "Finish selected.";
  }
  const auto refresh=item.category=="gloves"?Features::CosmeticRefresh::Gloves:
      item.category=="agents"?Features::CosmeticRefresh::Agent:
      item.category=="knives"?(Features::CosmeticRefresh::Knife|Features::CosmeticRefresh::Paint):
      Features::CosmeticRefresh::Paint;
  Features::Skins::Retry(refresh);
}

void LoadoutControls(const Config::GlobalSettings &settings) {
  bool knives = settings.skins.butterflyEnabled, finishes = settings.skins.enabled;
  bool agents = settings.skins.agentsEnabled, gloves = settings.skins.gloves.enabled;
  if (ImGui::Checkbox("Knife models", &knives)) Config::MutateSettingsVoid([&](auto &s) { s.skins.butterflyEnabled = knives; });
  if (ImGui::Checkbox("Gun finishes", &finishes)) Config::MutateSettingsVoid([&](auto &s) { s.skins.enabled = finishes; });
  if (ImGui::Checkbox("Agent models", &agents)) Config::MutateSettingsVoid([&](auto &s) { s.skins.agentsEnabled = agents; });
  if (ImGui::Checkbox("Glove finishes", &gloves)) Config::MutateSettingsVoid([&](auto &s) { s.skins.gloves.enabled = gloves; });
  UI::HelpText("Save your loadout and favorites in Settings > Profiles.");
  UI::HelpText("Disabling stops new changes. Existing changes last until the game recreates the item or player.");
}
}
void RenderTabSkins(int subTab) {
  (void)subTab;
  const auto &catalog = Features::GetCosmeticCatalog();
  if (!catalog.Error().empty()) {
    ImGui::TextWrapped("Cosmetic catalog unavailable: %s", catalog.Error().c_str());
    UI::HelpText("Install assets/cosmetics beside the application, then restart the overlay.");
    return;
  }
  ImGui::PushFont(ImGuiManager::GetMenuFont(), UI::Px(14));
  const auto settings = Config::CopySettings();
  const auto spacing = ImGui::GetStyle().ItemSpacing;
  const float available = ImGui::GetContentRegionAvail().x;
  const float tabWidth = std::clamp((available - 3 * spacing.x) / 4, 1.0f, UI::Px(100));
  ImGui::PushFont(ImGuiManager::GetHeadingFont(), UI::Px(11));
  for (int i = 0; i < IM_ARRAYSIZE(categories); ++i) {
    if (i) ImGui::SameLine();
    if (UI::Pill(categoryNames[i], category == i, {tabWidth, UI::Px(32)}) && category != i) {
      category = i;
      selected.clear();
      notice.clear();
    }
  }
  ImGui::PopFont();

  ImGui::PushID(category);
  auto &filters = categoryFilters[category];
  const float buttonWidth = std::max(1.0f, std::min(UI::Px(116), (available - spacing.x) / 2));
  const int activeFilters = filters.ActiveCount();
  const std::string filterLabel = activeFilters ?
      "Filters (" + std::to_string(activeFilters) + ")###Filters" : "Filters###Filters";
  if (ImGui::Button(filterLabel.c_str(), {buttonWidth, 0}))
    ImGui::OpenPopup("SkinFilters");
  bool filtersChanged = false;
  const float popupWidth = std::min(UI::Px(328), ImGui::GetIO().DisplaySize.x * 0.9f);
  ImGui::SetNextWindowSizeConstraints({popupWidth, 0}, {popupWidth, ImGui::GetIO().DisplaySize.y * 0.9f});
  if (ImGui::BeginPopup("SkinFilters")) {
    UI::SectionHeader("Filters");
    ImGui::SetNextItemWidth(-FLT_MIN);
    filtersChanged |= ImGui::InputTextWithHint("##Search", "Search this category", filters.query, sizeof(filters.query));
    std::vector<std::string> groups, rarities;
    for (const auto &item : catalog.Items()) {
      if (item.category != categories[category]) continue;
      const auto label = GroupName(item);
      if (std::ranges::find(groups, label) == groups.end()) groups.push_back(label);
      if (std::ranges::find(rarities, item.rarity) == rarities.end()) rarities.push_back(item.rarity);
    }
    std::ranges::sort(groups);
    std::ranges::sort(rarities);
    filtersChanged |= StringCombo(category == 3 ? "Team" : "Item", filters.group,
                                  category == 3 ? "Both teams" : "All items", groups);
    filtersChanged |= StringCombo("Rarity", filters.rarity, "All rarities", rarities);
    const char *sortNames[]{"Name", "Rarity"};
    filtersChanged |= UI::Combo("Sort by", &filters.sort, sortNames, 2);
    filtersChanged |= ImGui::Checkbox("Favorites only", &filters.favoritesOnly);
    if (filters.ActiveCount() > 0 && ImGui::Button("Reset filters", {-FLT_MIN, 0})) {
      filters = {};
      filtersChanged = true;
    }
    ImGui::EndPopup();
  }
  ImGui::SameLine();
  if (ImGui::Button("Loadout", {buttonWidth, 0})) ImGui::OpenPopup("SkinLoadout");
  ImGui::SetNextWindowSizeConstraints({popupWidth, 0}, {popupWidth, ImGui::GetIO().DisplaySize.y * 0.9f});
  if (ImGui::BeginPopup("SkinLoadout")) {
    UI::SectionHeader("Saved loadout");
    LoadoutControls(settings);
    ImGui::EndPopup();
  }

  const auto search = Features::CosmeticSearchText(filters.query);
  std::vector<const CosmeticItem *> filtered;
  const CosmeticItem *detail = nullptr;
  for (const auto &item : catalog.Items()) {
    if (item.category != categories[category] ||
        (!filters.group.empty() && GroupName(item) != filters.group) ||
        (!filters.rarity.empty() && item.rarity != filters.rarity) ||
        (filters.favoritesOnly && !Favorite(settings, item)) ||
        (!search.empty() && item.search.find(search) == std::string::npos))
      continue;
    filtered.push_back(&item);
  }
  if (filters.sort) std::stable_sort(filtered.begin(), filtered.end(), [](auto *a, auto *b) {
    const auto rank = [](const std::string &color) {
      constexpr const char *order[]{"#b0c3d9", "#5e98d9", "#4b69ff", "#8847ff", "#d32ce6", "#eb4b4b", "#e4ae39"};
      return std::find(std::begin(order), std::end(order), color) - std::begin(order);
    };
    return rank(a->color) > rank(b->color);
  });
  const auto current = std::ranges::find_if(filtered, [](const auto *item) { return item->id == selected; });
  bool detailChanged = false;
  if (current != filtered.end()) {
    detail = *current;
  } else if (!filtered.empty()) {
    detail = filtered.front();
    Select(*detail, settings);
    detailChanged = true;
  }
  if (available - 2 * (buttonWidth + spacing.x) >= UI::Px(75)) {
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%zu items", filtered.size());
  }

  const float bodyHeight = std::max(1.0f, ImGui::GetContentRegionAvail().y);
  const bool wide = available >= UI::Px(472);
  const float detailWidth = wide ? std::min(UI::Px(270), available * 0.48f) : available;
  const float gridWidth = wide ? available - detailWidth - spacing.x : available;
  const float gridHeight = wide ? bodyHeight : std::max(1.0f, (bodyHeight - spacing.y) * 0.44f);
  const float detailHeight = wide ? bodyHeight : std::max(1.0f, bodyHeight - gridHeight - spacing.y);
  const float cardHeight = std::clamp(gridHeight, UI::Px(98), UI::Px(158));
  if (filtersChanged) ImGui::SetNextWindowScroll({-1, 0});
  if (ImGui::BeginChild("CosmeticGrid", {gridWidth, gridHeight}, ImGuiChildFlags_None,
                        ImGuiWindowFlags_AlwaysVerticalScrollbar)) {
    const float innerWidth = ImGui::GetContentRegionAvail().x;
    const int columns = std::max(1, static_cast<int>((innerWidth + spacing.x) / UI::Px(174)));
    const float cardWidth = (innerWidth - (columns - 1) * spacing.x) / columns;
    if (filtered.empty())
      ImGui::TextWrapped("No matching items. Use Filters to change or reset your search.");
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>((filtered.size() + columns - 1) / columns), cardHeight + spacing.y);
    while (clipper.Step()) {
      for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
        for (int col = 0; col < columns; ++col) {
          const auto index = static_cast<size_t>(row * columns + col);
          if (index >= filtered.size()) break;
          if (col) ImGui::SameLine();
          if (Card(*filtered[index], cardWidth, cardHeight, settings) && detail != filtered[index]) {
            detail = filtered[index];
            Select(*detail, settings);
            detailChanged = true;
          }
        }
      }
    }
  }
  ImGui::EndChild();
  if (wide) ImGui::SameLine();
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
  if (ImGui::BeginChild("CosmeticDetail", {detailWidth, detailHeight},
                        ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding,
                        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
    const auto status = Features::Skins::Status();
    const auto footerSpace = ImGui::GetContentRegionAvail();
    const float actionHeight = UI::Px(36);
    const float retryHeight = ImGui::GetFrameHeight();
    const float retryWidth = std::min(UI::Px(54), footerSpace.x * 0.4f);
    const float statusWidth = std::max(1.0f, status.retryAvailable ?
        footerSpace.x - spacing.x - retryWidth : footerSpace.x);
    const float messageHeight = ImGui::CalcTextSize(status.message.c_str(), nullptr, false, statusWidth).y;
    const float statusLimit = std::max(retryHeight,
        std::min(UI::Px(100), footerSpace.y - actionHeight - UI::Px(36) - 2 * spacing.y));
    const float statusHeight = std::clamp(messageHeight, retryHeight, statusLimit);
    const float footerHeight = actionHeight + statusHeight + 2 * spacing.y;
    if (detailChanged) ImGui::SetNextWindowScroll({-1, 0});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4{});
    if (ImGui::BeginChild("ItemSettings", {0, -footerHeight}, ImGuiChildFlags_NavFlattened)) {
      if (detail) Detail(*detail, settings, !wide);
      else UI::HelpText("No item selected.");
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::BeginDisabled(!detail);
    const bool agent = detail && detail->category == "agents";
    const char *applyLabel = agent ? (detail->team == 2 ? "Assign to T###Apply" : "Assign to CT###Apply") : "Apply###Apply";
    if (ImGui::Button(applyLabel, {-FLT_MIN, actionHeight}) && detail) Apply(*detail);
    ImGui::EndDisabled();
    const auto statusFlags = messageHeight > statusHeight ? ImGuiWindowFlags_AlwaysVerticalScrollbar :
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4{});
    if (ImGui::BeginChild("CosmeticStatus", {statusWidth, statusHeight}, ImGuiChildFlags_None,
                          statusFlags | ImGuiWindowFlags_NoSavedSettings)) {
      ImGui::SetCursorPosY(std::max(0.0f, (statusHeight - messageHeight) * 0.5f));
      ImGui::PushTextWrapPos(0);
      ImGui::TextUnformatted(status.message.c_str());
      ImGui::PopTextWrapPos();
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    if (status.retryAvailable) {
      ImGui::SameLine();
      if (ImGui::Button("Retry", {retryWidth, retryHeight})) Features::Skins::Retry();
    }
  }
  ImGui::EndChild();
  ImGui::PopStyleColor();
  ImGui::PopID();
  ImGui::PopFont();
}
} // namespace Render
