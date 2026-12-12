#include "features/bomb/bomb.h"
#include "features/grenades/grenades.h"
#include "features/misc/misc.h"
#include "features/radar/radar.h"
#include "features/sound_esp/sound_esp.h"
#include "features/feature_frame.h"
#include "render/draw/draw_list.h"
#include "render/menu/menu.h"
#include "render/overlay/overlay.h"
#include "utils/logger.h"
#include "physics_glb_fixture.h"
#include <imgui_internal.h>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <thread>
#include <windows.h>

namespace {
void Require(bool condition, const char *message) {
  if (!condition) throw std::runtime_error(message);
}
void BeginFrame() { ImGui::GetIO().DeltaTime = 1.0f / 60.0f; ImGui::NewFrame(); }
void EndFrame() { ImGui::Render(); }
int BackgroundVertices() { return ImGui::GetBackgroundDrawList()->VtxBuffer.Size; }

void CheckDirectLog() {
  const auto path = std::filesystem::current_path() /
      ("direct-session-test-" + std::to_string(GetCurrentProcessId()) + ".log");
  struct Cleanup {
    std::filesystem::path path;
    ~Cleanup() {
      Utils::Logger::Shutdown();
      std::error_code error;
      std::filesystem::remove(path, error);
    }
  } cleanup{path};
  Utils::Logger::Init(path);
  std::cout << "earlier session\n";
  Utils::Logger::Shutdown();
  Utils::Logger::Init(path);
  std::cout << "direct standard output\n";
  std::cerr << "direct standard error\n";
  const auto message = std::string(1200, 'x') + " end of debug line";
  Utils::Logger::Debug("%s", message.c_str());
  std::ifstream file(path, std::ios::binary);
  const std::string log{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  Require(log.find("earlier session") == std::string::npos, "Direct launch retained previous logs");
  Require(log.find("direct standard output") != std::string::npos &&
          log.find("direct standard error") != std::string::npos &&
          log.find("[DEBUG] " + message) != std::string::npos,
          "Direct session did not persist both streams and the full debug line");
}
}
namespace Render {
bool Menu::IsOpen() { return false; }
int Overlay::GetGameWidth() { return 800; }
int Overlay::GetGameHeight() { return 600; }
}

int main() try {
  CheckDirectLog();
  Render::DrawList draw;
  float white[]{1, 1, 1, 1};
  // These calls used to dereference a missing ImGui context despite their null guard.
  draw.DrawLine(0, 0, 10, 10, white);
  draw.DrawCircle(1, 1, 2, white);
  ImGui::CreateContext();
  struct Cleanup { ~Cleanup() { ImGui::DestroyContext(); } } cleanup;
  auto &io = ImGui::GetIO();
  io.IniFilename = nullptr; io.DisplaySize = {800, 600};
  unsigned char *pixels = nullptr; int width = 0, height = 0;
  io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
  Require(pixels && width > 0 && height > 0, "Font atlas unavailable");
  io.Fonts->SetTexID(1);
  draw.DrawLine(0, 0, 10, 10, white); // A context alone is not an active frame.

  Core::GameSnapshot game;
  game.localPawn = 1; game.localAlive = true; game.localTeam = 2;
  game.viewMatrix.m[0][0] = game.viewMatrix.m[1][1] = 0.01f;
  game.viewMatrix.m[3][3] = 1;
  Config::GlobalSettings settings;
  BeginFrame();
  draw.DrawLine(std::numeric_limits<float>::quiet_NaN(), 0, 1, 1, white);
  draw.DrawFilledRect(0, 0, -1, 1, white);
  Require(BackgroundVertices() == 0, "Invalid geometry reached the draw list");
  draw.DrawLine(1, 1, 10, 10, white);
  Require(BackgroundVertices() > 0, "Valid drawing was rejected");
  EndFrame();
  draw.DrawCircle(1, 1, 2, white); // An ended frame must not accept drawing.

  settings.radar.enabled = true; settings.radar.visibleCheck = false;
  settings.radar.enemyColor[0] = 0.12f; settings.radar.enemyColor[1] = 0.56f;
  settings.radar.enemyColor[2] = 0.98f; settings.radar.enemyColor[3] = 0.2f;
  SDK::Entity enemy; enemy.address = 2; enemy.health = 100; enemy.team = 3;
  enemy.renderPosition = {10000, 10000, 0}; game.players = {enemy};
  Features::Radar radar;
  for (int stretch = 0; stretch < 4; ++stretch) {
    settings.radar.stretchType = stretch;
    BeginFrame(); radar.Render({game, settings}, draw);
    auto *window = ImGui::FindWindowByName("Radar Overlay");
    Require(window != nullptr, "Radar window missing");
    const auto rgb = ImGui::ColorConvertFloat4ToU32({0.12f, 0.56f, 0.98f, 1}) & 0xFFFFFF;
    int dots = 0;
    for (const auto &vertex : window->DrawList->VtxBuffer) {
      Require(std::isfinite(vertex.pos.x) && std::isfinite(vertex.pos.y), "Radar emitted nonfinite geometry");
      if ((vertex.col & 0xFFFFFF) != rgb || !(vertex.col >> 24)) continue;
      ++dots;
      Require((vertex.col >> 24) <= 51, "Radar overwrote configured dot opacity");
      Require(window->InnerClipRect.Contains(vertex.pos), "Stretched radar dot escaped its content region");
    }
    Require(dots > 0, "Radar rendered no enemy dot");
    EndFrame();
    ImGui::SetWindowSize("Radar Overlay", {120, 120});
  }

  Features::SoundEsp sound;
  settings.soundEsp.enabled = true; game.frameTimeSeconds = 10;
  SDK::MovementAudioEvent event; event.id = 1; event.timeSeconds = 1;
  game.movementAudioEvents = {event}; sound.Update({game, settings});
  BeginFrame(); sound.Render({game, settings}, draw);
  Require(BackgroundVertices() == 0, "Expired audio event restarted as a new ring"); EndFrame();
  event.id = 2; event.timeSeconds = 9.9f; game.movementAudioEvents = {event};
  sound.Update({game, settings});
  BeginFrame(); sound.Render({game, settings}, draw);
  Require(BackgroundVertices() > 0, "Fresh sound event rendered no ring"); EndFrame();
  sound.OnDisable();
  BeginFrame(); sound.Render({game, settings}, draw);
  Require(BackgroundVertices() == 0, "Disabled sound retained rings"); EndFrame();

  Features::Misc misc; settings.misc.awpCrosshair = true; game.localWeaponName = "awp";
  game.localAlive = false;
  BeginFrame(); misc.Render({game, settings}, draw);
  Require(BackgroundVertices() == 0, "Dead player has an AWP crosshair"); EndFrame();
  game.localAlive = true;
  BeginFrame(); misc.Render({game, settings}, draw);
  Require(BackgroundVertices() > 0, "Live unscoped AWP has no crosshair"); EndFrame();
  game.localScoped = true;
  BeginFrame(); misc.Render({game, settings}, draw);
  Require(BackgroundVertices() == 0, "Scoped AWP retained overlay crosshair"); EndFrame();

  Features::Bomb bomb; settings.bomb.enabled = true;
  game.bombInfo = {true, 20, 40, true, 5, 1}; bomb.Update({game, settings});
  BeginFrame(); bomb.Render({game, settings}, draw);
  auto *bombWindow = ImGui::FindWindowByName("##BombTimer");
  Require(bombWindow && bombWindow->Size.y == 82 && bombWindow->Pos.y + bombWindow->Size.y <= 600,
          "Defuse panel does not fit its content or viewport"); EndFrame();
  game.bombInfo.timeLeft = std::numeric_limits<float>::quiet_NaN(); bomb.Update({game, settings});
  BeginFrame(); bomb.Render({game, settings}, draw);
  Require(bombWindow->LastFrameActive < ImGui::GetFrameCount(), "Invalid bomb time rendered a timer"); EndFrame();
  wchar_t executable[32768]{};
  const auto executableLength=GetModuleFileNameW(nullptr,executable,32768);
  Require(executableLength>0&&executableLength<32768,"No complete test executable path");
  const auto fixtureName="__hud_fixture_"+std::to_string(GetCurrentProcessId());
  const auto fixturePath=std::filesystem::path(executable).parent_path()/"assets"/"maps"/(fixtureName+"_physics.glb");
  struct MapCleanup {
    std::filesystem::path path;
    ~MapCleanup(){std::error_code ec;std::filesystem::remove(path,ec);std::filesystem::remove(path.parent_path(),ec);}
  } mapCleanup{fixturePath};
  std::filesystem::create_directories(fixturePath.parent_path());
  TestSupport::WritePhysicsGlb(fixturePath);
  Features::Grenades grenades; // Stop/drain consumers before fixture removal.
  settings=Config::GlobalSettings{}; // Grenades alone; all ESP/Chams/input features are off.
  settings.grenades.enabled = true;
  settings.grenades.preview = false;
  settings.grenades.futurePaths = false;
  settings.grenades.labels = false;
  game.publishedAt = std::chrono::steady_clock::now();
  Features::Grenade::Projectile projectile;
  projectile.address = 10; projectile.identity = 11;
  projectile.kind = Features::Grenade::Kind::HE; projectile.position = {0, 0, 10};
  game.grenades.projectiles = {projectile};
  game.grenades.projectileSchemaAvailable = true;
  game.grenades.projectileReadComplete = true;
  grenades.Update({game, settings});
  BeginFrame(); grenades.Render({game, settings}, draw);
  Require(BackgroundVertices()==0,"Grenade geometry rendered before the map was ready");EndFrame();
  game.grenades.projectileReadComplete = false;
  BeginFrame(); grenades.Render({game, settings}, draw);
  Require(BackgroundVertices() > 0, "Grenade data warning was hidden in Minimal mode");
  for (const auto &vertex : ImGui::GetBackgroundDrawList()->VtxBuffer)
    Require(vertex.pos.y > 540, "Incomplete grenade data produced geometry before the map was ready");
  EndFrame();
  game.grenades.projectileReadComplete = true;
  game.mapName=fixtureName;
  const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
  while(!grenades.MapReady()&&std::chrono::steady_clock::now()<deadline) {
    game.publishedAt=std::chrono::steady_clock::now();grenades.Update({game,settings});
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  Require(grenades.MapReady(),"Independent grenade map load failed");
  BeginFrame();grenades.Render({game,settings},draw);
  const int grenadeMarkerVertices = BackgroundVertices();
  Require(grenadeMarkerVertices > 0, "Flying grenade marker missing after map became ready"); EndFrame();
  projectile.position.x = 20; game.grenades.projectiles = {projectile};
  grenades.Update({game, settings});
  BeginFrame(); grenades.Render({game, settings}, draw);
  Require(BackgroundVertices() > grenadeMarkerVertices, "Observed movement did not produce a trail"); EndFrame();
  projectile.spawnTime = 2; game.grenades.projectiles = {projectile};
  grenades.Update({game, settings});
  BeginFrame(); grenades.Render({game, settings}, draw);
  Require(BackgroundVertices() == grenadeMarkerVertices, "Reused entity inherited another grenade's trail"); EndFrame();
  settings.grenades.projectiles=false;settings.grenades.preview=true;
  game.grenades.projectiles.clear();game.grenades.heldSchemaAvailable=true;game.grenades.heldReadComplete=true;
  auto &heldGrenade=game.grenades.held;
  heldGrenade.valid=true;heldGrenade.pinPulled=true;heldGrenade.weapon=0x20000;
  heldGrenade.kind=Features::Grenade::Kind::HE;heldGrenade.eye={-1000,-1000,10000};
  game.viewMatrix={};game.viewMatrix.m[0][0]=game.viewMatrix.m[1][1]=0.001f;
  game.viewMatrix.m[0][3]=game.viewMatrix.m[1][3]=game.viewMatrix.m[3][3]=1;
  std::this_thread::sleep_for(std::chrono::milliseconds(60));
  game.publishedAt=std::chrono::steady_clock::now();grenades.Update({game,settings});
  BeginFrame();grenades.Render({game,settings},draw);
  Require(BackgroundVertices()>0,"Holding a grenade produced no path with all other features off");EndFrame();
  heldGrenade.throwTime=10;game.publishedAt=std::chrono::steady_clock::now();grenades.Update({game,settings});
  game.grenades.held={};game.publishedAt=std::chrono::steady_clock::now();grenades.Update({game,settings});
  BeginFrame();grenades.Render({game,settings},draw);
  Require(BackgroundVertices()>0,"Released trajectory vanished on weapon switch");EndFrame();
  game.publishedAt -= std::chrono::seconds(1);
  grenades.Update({game, settings});
  BeginFrame(); grenades.Render({game, settings}, draw);
  Require(BackgroundVertices() == 0, "Stale snapshot retained grenade geometry"); EndFrame();
  grenades.OnDisable();
  std::cout << "HUD: draw lifecycle, radar, audio, bomb, independent grenades, map-ready gating, hold/release retention and cleanup passed\n";
  return 0;
} catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
