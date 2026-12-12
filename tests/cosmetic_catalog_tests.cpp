#include "features/skins/cosmetic_catalog.h"
#include "features/skins/agent_model_program.h"
#include "features/skins/knife_inventory.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <windows.h>

namespace {
void Require(bool condition, const char *why) { if (!condition) throw std::runtime_error(why); }
int calls = 0;
void *expectedPawn = nullptr;
void SetModel(void *pawn, const char *path) {
  Require(pawn == expectedPawn && std::string(path) == "agents/models/test/test.vmdl", "Agent ABI/path changed"); ++calls;
}
void ProgramTest() {
  uintptr_t pawn = 0; expectedPawn = &pawn;
  uint8_t team = 2; int health = 100;
  const auto code = Features::Detail::BuildAgentModelProgram(reinterpret_cast<uintptr_t>(&pawn),
      reinterpret_cast<uintptr_t>(&SetModel), "agents/models/test/test.vmdl", reinterpret_cast<uintptr_t>(&team), 2,
      reinterpret_cast<uintptr_t>(&health));
  Require(!code.empty(), "Agent program missing");
  void *page = VirtualAlloc(nullptr, code.size(), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
  Require(page != nullptr, "Agent test allocation failed");
  struct Cleanup { void *p; ~Cleanup() { VirtualFree(p,0,MEM_RELEASE); } } cleanup{page};
  std::memcpy(page, code.data(), code.size()); DWORD old = 0;
  Require(VirtualProtect(page, code.size(), PAGE_EXECUTE_READ, &old) && FlushInstructionCache(GetCurrentProcess(), page, code.size()), "Agent program not executable");
  const auto run = reinterpret_cast<DWORD(WINAPI *)(void *)>(page);
  Require(run(nullptr) == 0 && calls == 1, "Agent model call failed");
  team = 3; Require(run(nullptr) == 1 && calls == 1, "Queued team change was not rejected");
  team = 2; health = 0; Require(run(nullptr) == 1 && calls == 1, "Dead player reached agent call");
  Require(Features::Detail::BuildAgentModelProgram(reinterpret_cast<uintptr_t>(&pawn), reinterpret_cast<uintptr_t>(&SetModel),
      "agents/models/../other.vmdl", reinterpret_cast<uintptr_t>(&team), 2, reinterpret_cast<uintptr_t>(&health)).empty(), "Invalid model path accepted");
}
}
int main(int argc, char **argv) try {
  Require(argc == 2, "Catalog path argument required");
  Features::CosmeticCatalog catalog;
  if (!catalog.Load(argv[1])) throw std::runtime_error("Real imported catalog failed validation: " + catalog.Error());
  Require(catalog.Items().size() > 2000, "Real imported catalog is incomplete");
  Require(catalog.LegacyModel(7,801)==true && catalog.LegacyModel(7,490)==true,
      "AK-47 Asiimov/Frontside Misty lost their legacy UV metadata");
  Require(catalog.LegacyModel(7,0)==false && !catalog.LegacyModel(7,999999).has_value(),
      "Original/unknown finish geometry was guessed or lost");
  int legacyGuns=0,currentGuns=0;
  int agents = 0, originals = 0, gloves = 0;
  std::array<bool,Features::kGloveDefinitionIds.size()> gloveTypes{};
  for (const auto &item : catalog.Items()) {
    if(item.category=="weapons") {
      Require(catalog.LegacyModel(item.definition,item.paint)==item.legacyModel,"Finish geometry lookup lost imported metadata");
      (item.legacyModel?legacyGuns:currentGuns)++;
    }
    if (item.category == "agents") {
      ++agents; Require(catalog.Agent(item.definition,item.team) != nullptr &&
          catalog.Agent(item.definition,item.team==2?3:2) == nullptr, "Agent team lookup failed");
    } else if (item.category == "gloves") {
      const auto type=std::ranges::find(Features::kGloveDefinitionIds,item.definition);
      Require(type!=Features::kGloveDefinitionIds.end() && item.paint>0 && !item.statTrak,
          "Catalog glove has no supported application definition or finish");
      gloveTypes[static_cast<size_t>(type-Features::kGloveDefinitionIds.begin())]=true;++gloves;
    } else Require(Features::SkinDefinitionIndex(item.definition) >= 0, "Catalog definition lacks configuration slot");
    if (item.category == "knives" && item.paint == 0) ++originals;
  }
  Require(agents > 50 && originals == static_cast<int>(Features::kKnifeDefinitionIds.size()), "Catalog category coverage incomplete");
  Require(legacyGuns==899 && currentGuns>0,"Legacy/current firearm coverage incomplete");
  Require(gloves==94 && std::ranges::all_of(gloveTypes,[](bool present){return present;}),
      "Real catalog does not cover every glove application type");
  Require(Features::KnifeSubclass(515) == 1353709123 && Features::KnifeSubclass(7) == 0, "Knife token derivation failed");
  for (const auto definition : Features::kKnifeDefinitionIds) Require(Features::CompatibleKnifeSubclass(definition, Features::KnifeSubclass(definition)), "Knife type has no matching token");
  const auto bad = std::filesystem::path(argv[1]).parent_path() / ("invalid-" + std::to_string(GetCurrentProcessId()) + ".json");
  struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code ec;std::filesystem::remove(path,ec); } } cleanup{bad};
  nlohmann::json source;
  { std::ifstream input(argv[1]);input>>source; }
  const auto weapon=std::ranges::find_if(source["entries"],[](const auto &row){return row["category"]=="weapons";});
  Require(weapon!=source["entries"].end(),"No weapon geometry fixture available");
  for(int invalid=0;invalid<4;++invalid) {
    auto one=*weapon;
    if(invalid==0) one.erase("legacy_model");
    if(invalid==1) one["legacy_model"]="true";
    if(invalid==2) one["legacy_model"]=1;
    nlohmann::json document{{"version",invalid==3?1:2},{"imported_at","synthetic"},{"entries",nlohmann::json::array({one})}};
    {std::ofstream file(bad);file<<document;}
    Require(!catalog.Load(bad) && catalog.Items().empty(),"Missing/invalid geometry or old catalog version was accepted");
  }
  auto conflict=*weapon;conflict["id"]="synthetic-conflict";conflict["legacy_model"]=!conflict["legacy_model"].get<bool>();
  {std::ofstream file(bad);file<<nlohmann::json{{"version",2},{"imported_at","synthetic"},
      {"entries",nlohmann::json::array({*weapon,conflict})}};}
  Require(!catalog.Load(bad) && catalog.Items().empty(),"Conflicting UV metadata accepted");
  for (const char *payload : {"null", "{}", R"({"version":2,"entries":[]})"}) {
    { std::ofstream file(bad); file << payload; }
    Require(!catalog.Load(bad) && catalog.Items().empty() && !catalog.Error().empty(), "Bad catalog retained stale entries");
  }
  ProgramTest();
  std::cout << "Catalog metadata, full definition coverage, agent teams, malformed catalogs and local agent ABI passed\n";
  return 0;
} catch (const std::exception &error) { std::cerr << error.what() << '\n';return 1; }
