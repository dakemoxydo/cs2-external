#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "application.h"
#include "config/config_manager.h"
#include "config/settings.h"
#include "core/constants.h"
#include "core/game/game_manager.h"
#include "core/game/visibility_manager.h"
#include "core/process/process.h"
#include "core/process/stealth.h"
#include "core/sdk/offsets.h"
#include "core/sdk/updater.h"
#include "core/utils/frame_pacer.h"
#include "features/chams/chams.h"
#include "features/feature_frame.h"
#include "features/feature_manager.h"
#include "input/input_manager.h"
#include "render/draw/draw_list.h"
#include "render/menu/menu.h"
#include "render/overlay/overlay.h"
#include "render/renderer/imgui_manager.h"
#include "render/renderer/renderer.h"
#include "ui/appearance.h"
#include "render/menu/menu_theme.h"
#include "utils/logger.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <iostream>
#include <shared_mutex>

namespace Core {

using Genesis::OverlayPhase;

namespace {

constexpr auto kGameMenuHandoff = std::chrono::milliseconds(125);

bool IsDesktopCursorVisible() {
    CURSORINFO cursor{};
    cursor.cbSize = sizeof(cursor);
    return GetCursorInfo(&cursor) && (cursor.flags & CURSOR_SHOWING) != 0;
}

bool IsForegroundGameWindow(HWND game) {
    if (!game || GetForegroundWindow() != game) {
        return false;
    }
    DWORD windowPid = 0;
    GetWindowThreadProcessId(game, &windowPid);
    return windowPid != 0 && windowPid == Process::GetProcessId();
}

} // namespace

Application::Application(HANDLE stopEvent, Genesis::OverlayPhaseChannel *phaseChannel)
    : stopEvent_(stopEvent), phaseChannel_(phaseChannel) {}

void Application::ReportPhase(OverlayPhase phase) {
    if (phase_ == phase) return;
    phase_ = phase;
    if (phaseChannel_) phaseChannel_->Publish(phase);
    if (phase == OverlayPhase::Ready) {
        Utils::Logger::Info("Overlay ready. Press [INSERT] to toggle the menu.");
    }
}

bool Application::StopRequested() const {
    return stopEvent_ && WaitForSingleObject(stopEvent_, 0) == WAIT_OBJECT_0;
}
Application::~Application() {
    // Shutdown is idempotent and also covers construction/initialization
    // failures that occur before Run() starts the memory thread.
    Shutdown();
}

bool Application::Initialize() {
    std::cout << "[App] Initialize() entry\n";
    Utils::Logger::Init("cs2overlay.log");
    Utils::Logger::Info("Application starting...");

    // Stealth setup must happen before the first Process::Attach.
    Core::Stealth::Apply();

    // Offsets — with timeout to avoid infinite blocking
    std::cout << "[App] Updating offsets...\n";
    Utils::Logger::Info("Updating offsets...");
    auto offsetJob = SDK::Updater::UpdateOffsets();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (offsetJob.IsValid() && !offsetJob.IsReady() &&
           std::chrono::steady_clock::now() < deadline && !StopRequested()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    if (StopRequested()) {
        return false;
    }
    if (offsetJob.IsValid() && !offsetJob.IsReady()) {
        Utils::Logger::Warn("Offset loading timed out (15s), continuing anyway");
        std::cout << "[App] Offset loading timed out, continuing...\n";
    } else if (!offsetJob.Succeeded()) {
        Utils::Logger::Warn("Offset loading failed, continuing with cached/default data");
        std::cout << "[App] Offset loading failed, continuing...\n";
    } else {
        std::cout << "[App] Offsets updated\n";
    }

    // Process
    std::cout << "[App] Attaching to cs2.exe...\n";
    Utils::Logger::Info("Attempting to attach to cs2.exe...");
    Process::Attach(L"cs2.exe");
    if (StopRequested()) {
        return false;
    }
    if (Process::GetProcessId() != 0) {
        Utils::Logger::Info("Hooked cs2.exe (PID: %d)", Process::GetProcessId());
        std::cout << "[App] cs2.exe hooked\n";
    } else {
        std::cout << "[App] cs2.exe NOT found, will retry in memory thread\n";
    }

    std::cout << "[App] Registering features...\n";
    Features::FeatureManager::RegisterAll();

    std::cout << "[App] Loading config...\n";
    if (!Config::ConfigManager::Load("default")) {
        const std::string configError = Config::ConfigManager::GetLastError();
        Utils::Logger::Warn("Config load failed: %s", configError.c_str());
        std::cout << "[App] Config load failed: " << configError << "\n";
    }
    Genesis::SharedAppearance().ImportLegacyTheme(Config::ReadSettings([](const auto &settings) {
        return Render::ThemeForPreset(settings.misc.menuTheme);
    }));

    if (!InitializeRendering()) {
        Utils::Logger::Info("Overlay unavailable at startup; will retry");
    }

    Utils::Logger::Info("Features initialized & config loaded");
    Utils::Logger::Info("Engine initialized");
    std::cout << "[App] Initialize() SUCCESS\n";

    return true;
}

bool Application::InitializeRendering() {
    // The overlay window can outlive a failed renderer init from a previous
    // attempt; only skip when the renderer actually came up. Destroying and
    // recreating both keeps the pair consistent.
    if (Render::Overlay::GetWindowHandle() &&
        Render::Renderer::GetDevice() != nullptr) {
        return true;
    }
    if (Render::Overlay::GetWindowHandle()) {
        Render::Overlay::Destroy();
    }
    const auto created = Render::Overlay::Create();
    if (created == Render::Overlay::CreateResult::WaitingForWindow) {
        ReportPhase(OverlayPhase::WaitingForWindow);
        return false;
    }
    if (created == Render::Overlay::CreateResult::Failed) {
        if (phase_ != OverlayPhase::GraphicsError) {
            Utils::Logger::Error("Could not create the overlay window");
        }
        ReportPhase(OverlayPhase::GraphicsError);
        return false;
    }
    // Keep an actionable error visible during retries.
    if (phase_ != OverlayPhase::GraphicsError) ReportPhase(OverlayPhase::PreparingGraphics);
    if (!Render::Renderer::Init(Render::Overlay::GetWindowHandle())) {
        ReportPhase(OverlayPhase::GraphicsError);
        Render::Overlay::Destroy();
        return false;
    }
    if (!Render::ImGuiManager::Init()) {
        if (phase_ != OverlayPhase::GraphicsError) {
            Utils::Logger::Error("Could not initialize the overlay interface");
        }
        ReportPhase(OverlayPhase::GraphicsError);
        Render::ImGuiManager::Shutdown();
        Render::Renderer::Shutdown();
        Render::Overlay::Destroy();
        return false;
    }
    if (auto *feature = Features::FeatureManager::GetFeature("Chams")) {
        auto *chams = dynamic_cast<Features::Chams *>(feature);
        if (chams && !chams->Warmup()) {
            Utils::Logger::Warn("Chams warmup failed");
        }
    }
    Core::GameManager::SetScreenSize(Render::Overlay::GetGameWidth(),
                                     Render::Overlay::GetGameHeight());
    return true;
}

bool Application::RecoverRendering() {
    ReportPhase(OverlayPhase::RecoveringGraphics);
    Render::ImGuiManager::Shutdown();
    Render::Renderer::Shutdown();
    if (Render::Renderer::Init(Render::Overlay::GetWindowHandle()) &&
        Render::ImGuiManager::Init()) {
        return true;
    }
    Utils::Logger::Error("Renderer recovery failed; stopping application");
    ReportPhase(OverlayPhase::GraphicsFailed);
    state_.running = false;
    return false;
}

bool Application::Run() {
    memoryThread_ = std::thread(&Application::MemoryThreadLoop, this);
    return RenderLoop();
}

void Application::SetGameUpdatesNeeded(bool needed) {
    if (gameUpdatesNeeded_.load(std::memory_order_relaxed) == needed) {
        return;
    }
    {
        std::lock_guard lock(gameUpdateMutex_);
        gameUpdatesNeeded_.store(needed, std::memory_order_relaxed);
    }
    if (needed) {
        gameUpdateWake_.notify_one();
    }
}

void Application::Shutdown() {
    // Guard against double shutdown
    bool expected = false;
    if (!shutdownCalled_.compare_exchange_strong(expected, true)) {
        return; // Already shutting down
    }

    Utils::Logger::Info("Shutting down...");
    {
        std::lock_guard lock(gameUpdateMutex_);
        state_.running = false;
    }
    gameUpdateWake_.notify_one();
    state_.shouldClose = true;

    if (memoryThread_.joinable() &&
        std::this_thread::get_id() != memoryThread_.get_id()) {
        memoryThread_.join();
    }

    VisibilityManager::ResetProcessState();
    SDK::Updater::Shutdown();
    Input::InputManager::SetMouseTarget(nullptr);
    Features::FeatureManager::ShutdownAll();
    Render::ImGuiManager::Shutdown();
    Render::Renderer::Shutdown();
    Render::Overlay::Destroy();
    Process::Detach();
    Utils::Logger::Shutdown();
}

void Application::MemoryThreadLoop() {
    try {
        // High-resolution pacing: std::sleep_for quantizes to ~15.6ms unless
        // the system timer resolution is raised, which caused UPS overshoot
        // and irregular snapshot publication (render-visible stutter).
        Core::FramePacer pacer;

        // Reset when the process is gone so a fresh CS2 session retries the
        // attach immediately instead of waiting out the previous interval.
        bool hadProcess = Process::GetProcessId() != 0;
        auto lastAttach = std::chrono::steady_clock::now();

        while (state_.running) {
            auto frameStart = std::chrono::steady_clock::now();

            bool hasProcess = Process::GetProcessId() != 0;
            if (hasProcess) {
                hadProcess = true;
            } else {
                if (hadProcess) {
                    // CS2 just died: allow immediate reattach attempt.
                    hadProcess = false;
                    GameManager::Update();
                    lastAttach = frameStart - std::chrono::seconds(
                                       Constants::AUTO_ATTACH_INTERVAL_SEC);
                }
                if (std::chrono::duration_cast<std::chrono::seconds>(
                        std::chrono::steady_clock::now() - lastAttach).count() >= Constants::AUTO_ATTACH_INTERVAL_SEC) {
                    Utils::Logger::Info("Waiting for cs2.exe...");
                    Process::Attach(L"cs2.exe");
                    hasProcess = Process::GetProcessId() != 0;
                    hadProcess = hasProcess;
                    if (hasProcess) {
                        Utils::Logger::Info("Hooked cs2.exe (PID: %d)", Process::GetProcessId());
                    }
                    lastAttach = std::chrono::steady_clock::now();
                }
            }

            if (hasProcess) {
                GameManager::Update();
            }

            if (!hasProcess || !gameUpdatesNeeded_.load(std::memory_order_relaxed)) {
                std::unique_lock lock(gameUpdateMutex_);
                gameUpdateWake_.wait_until(lock, frameStart + std::chrono::milliseconds(100),
                                           [this, hasProcess] {
                    return !state_.running ||
                           (hasProcess && gameUpdatesNeeded_.load(std::memory_order_relaxed));
                });
                continue;
            }

            const int configuredUps = Config::ReadSettings([](const auto &settings) {
                return settings.performance.upsLimit;
            });
            const int ups = (std::clamp)(configuredUps > 0 ? configuredUps : Constants::DEFAULT_UPS_LIMIT,
                                         10, 500);
            pacer.PaceTo(frameStart, std::chrono::duration<double>(1.0 / ups));
        }
    } catch (const std::exception& e) {
        Utils::Logger::Error("MemoryThreadLoop exception: %s", e.what());
    } catch (...) {
        Utils::Logger::Error("MemoryThreadLoop unknown exception");
    }
}

bool Application::RenderLoop() {
    try {
        Core::FramePacer pacer;

        while (state_.running) {
            auto frameStart = std::chrono::steady_clock::now();

            bool overlayEscapePressed = false;
            MSG msg;
            while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
                if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE &&
                    (msg.lParam & (1L << 30)) == 0 &&
                    msg.hwnd == Render::Overlay::GetWindowHandle()) {
                    overlayEscapePressed = true;
                }
                TranslateMessage(&msg);
                DispatchMessage(&msg);
                if (msg.message == WM_QUIT) {
                    state_.running = false;
                }
            }

            if (!state_.running || StopRequested()) break;
            Input::InputManager::Poll();
            if (!IsForegroundGameWindow(Render::Overlay::GetCS2WindowHandle())) {
                Input::InputManager::SetMouseTarget(nullptr);
            }
            if (Input::InputManager::IsKeyDown(VK_END) || Render::Menu::ShouldClose()) {
                state_.running = false;
                break;
            }

            if (!Render::Overlay::GetWindowHandle()) {
                if (!InitializeRendering()) {
                    SetGameUpdatesNeeded(false);
                    std::this_thread::sleep_for(std::chrono::milliseconds(250));
                    continue;
                }
            }

            const auto window = Render::Overlay::UpdatePosition();
            if (window == Render::Overlay::WindowState::Unavailable ||
                window == Render::Overlay::WindowState::PositionFailed) {
                if (window == Render::Overlay::WindowState::PositionFailed) {
                    if (phase_ != OverlayPhase::GraphicsError) {
                        Utils::Logger::Error("Could not position the overlay window");
                    }
                    ReportPhase(OverlayPhase::GraphicsError);
                } else {
                    ReportPhase(OverlayPhase::WaitingForWindow);
                }
                pendingMenuWindow_ = nullptr;
                pendingMenuRestore_ = nullptr;
                closeOnEscapeRelease_ = false;
                Input::InputManager::SetMouseTarget(nullptr);
                SetGameUpdatesNeeded(false);
                pacer.PaceTo(frameStart, std::chrono::milliseconds(50));
                continue;
            }
            if (window == Render::Overlay::WindowState::Resized) {
                const int width = Render::Overlay::GetGameWidth();
                const int height = Render::Overlay::GetGameHeight();
                if (!Render::Renderer::HandleResize(width, height)) {
                    Utils::Logger::Warn("Renderer resize failed; recreating graphics resources");
                    if (!RecoverRendering()) break;
                }
                Core::GameManager::SetScreenSize(width, height);
            }

            const auto frameSettings = Config::CopySettings();
            ProcessInput(overlayEscapePressed);

            const bool espEnabled = frameSettings.esp.enabled;
            GameManager::EnableBoneRead(frameSettings.aimbot.enabled);
            GameManager::EnableSkeletonRead(espEnabled && frameSettings.esp.showBones);
            GameManager::EnableChamsRead(frameSettings.chams.enabled);
            GameManager::EnableWeaponRead(espEnabled && frameSettings.esp.showWeapon);
            GameManager::EnableGrenadeRead(frameSettings.grenades.enabled);

            if (Render::Menu::NeedsRender() || Features::FeatureManager::HasEnabledFeatures()) {
                const auto gameSnapshot = GameManager::GetSnapshot();
                Input::InputManager::SetMouseTarget(
                    IsForegroundGameWindow(Render::Overlay::GetCS2WindowHandle()) &&
                    !Render::Menu::IsOpen() ? Render::Overlay::GetCS2WindowHandle() : nullptr);
                const Features::FeatureFrame featureFrame{*gameSnapshot, frameSettings};
                Features::FeatureManager::UpdateAll(featureFrame);
                Render::ImGuiManager::NewFrame();
                Render::Menu::Render();
                Render::DrawList drawList;
                Features::FeatureManager::RenderAll(featureFrame, drawList);
                Render::ImGuiManager::Render();
            }
            SetGameUpdatesNeeded(Features::FeatureManager::HasEnabledFeatures());

            if (!Render::Renderer::EndFrame(frameSettings.performance.vsyncEnabled)) {
                if (!RecoverRendering()) break;
                pacer.PaceTo(frameStart, std::chrono::milliseconds(50));
                continue;
            }
            ReportPhase(OverlayPhase::Ready);

            int fps = frameSettings.performance.fpsLimit;
            if (fps <= 0) fps = Constants::DEFAULT_FPS_LIMIT;
            fps = (std::clamp)(fps, 10, 500);
            pacer.PaceTo(frameStart, std::chrono::duration<double>(1.0 / fps));
        }
    } catch (const std::exception& e) {
        Utils::Logger::Error("RenderLoop exception: %s", e.what());
        ReportPhase(OverlayPhase::RuntimeFailed);
    } catch (...) {
        Utils::Logger::Error("RenderLoop unknown exception");
        ReportPhase(OverlayPhase::RuntimeFailed);
    }

    Shutdown();
    return phase_ != OverlayPhase::GraphicsFailed && phase_ != OverlayPhase::RuntimeFailed;
}

void Application::ProcessInput(bool overlayEscapePressed) {
    const bool insert = Input::InputManager::IsKeyPressed(VK_INSERT);
    const bool menuOpen = Render::Menu::IsOpen();
    if (!insert && !menuOpen && !pendingMenuWindow_ && !pendingMenuRestore_) {
        return;
    }

    const bool escapePressed = Input::InputManager::IsKeyPressed(VK_ESCAPE);
    const bool escapeDown = Input::InputManager::IsKeyDown(VK_ESCAPE);
    const HWND game = Render::Overlay::GetCS2WindowHandle();
    const HWND overlay = Render::Overlay::GetWindowHandle();
    const HWND foreground = GetForegroundWindow();
    const auto now = std::chrono::steady_clock::now();

    if (pendingMenuRestore_) {
        if (game != pendingMenuRestore_ || now >= menuRestoreDeadline_ ||
            (foreground != game && foreground != overlay)) {
            pendingMenuRestore_ = nullptr;
        } else {
            if (IsForegroundGameWindow(game) && IsDesktopCursorVisible() &&
                Input::InputManager::SendEscapeToForeground(game)) {
                pendingMenuRestore_ = nullptr;
            }
            return;
        }
    }

    if (menuOpen) {
        if (Render::Menu::ConsumeCloseRequest()) {
            closeOnEscapeRelease_ = true;
        } else if (foreground != overlay) {
            closeOnEscapeRelease_ = false;
        } else if (escapePressed || overlayEscapePressed) {
            closeOnEscapeRelease_ = true;
        }
        // Keep focus until the physical key is released so its repeats stay out of the game.
        if (escapeDown || (!insert && !closeOnEscapeRelease_)) return;
        closeOnEscapeRelease_ = false;
        if (game && game == gameMenuOpenedByOverlay_ &&
            (foreground == overlay || foreground == game)) {
            pendingMenuRestore_ = game;
            menuRestoreDeadline_ = now + kGameMenuHandoff;
        }
        gameMenuOpenedByOverlay_ = nullptr;
        Render::Menu::Toggle();
        state_.menuOpen = false;
        return;
    }

    gameMenuOpenedByOverlay_ = nullptr;
    if (pendingMenuWindow_) {
        if (escapePressed || game != pendingMenuWindow_ || foreground != game) {
            pendingMenuWindow_ = nullptr;
            return;
        }
        if (insert) {
            pendingMenuWindow_ = nullptr;
            pendingMenuRestore_ = game;
            menuRestoreDeadline_ = now + kGameMenuHandoff;
            return;
        }
        const bool cursorReleased = IsDesktopCursorVisible();
        if (now < menuOpenDeadline_ && !cursorReleased) return;
        if (cursorReleased) gameMenuOpenedByOverlay_ = game;
        pendingMenuWindow_ = nullptr;
    } else {
        if (!insert) return;
        if (IsForegroundGameWindow(game) && !IsDesktopCursorVisible() &&
            Input::InputManager::SendEscapeToForeground(game)) {
            // Let the game consume Esc and release the cursor before taking focus.
            pendingMenuWindow_ = game;
            menuOpenDeadline_ = now + kGameMenuHandoff;
            return;
        }
    }

    Render::Menu::Toggle();
    state_.menuOpen = Render::Menu::IsOpen();
}

void Application::CheckOffsetsUpdate() {
}

} // namespace Core
