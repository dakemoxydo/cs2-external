#pragma once
#include "app_state.h"
#include "overlay_phase.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <windows.h>

namespace Core {

class Application {
public:
    explicit Application(HANDLE stopEvent = nullptr, Genesis::OverlayPhaseChannel *phaseChannel = nullptr);
    ~Application();

    bool Initialize();
    bool Run();
    void Shutdown();

    AppState& GetState() { return state_; }
    const AppState& GetState() const { return state_; }

private:
    void MemoryThreadLoop();
    bool RenderLoop();
    void ProcessInput(bool overlayEscapePressed);
    void CheckOffsetsUpdate();
    bool InitializeRendering();
    bool RecoverRendering();
    bool StopRequested() const;
    void ReportPhase(Genesis::OverlayPhase phase);
    void SetGameUpdatesNeeded(bool needed);

    AppState state_;
    HANDLE stopEvent_;
    Genesis::OverlayPhaseChannel *phaseChannel_;
    Genesis::OverlayPhase phase_ = Genesis::OverlayPhase::Starting;
    HWND pendingMenuWindow_ = nullptr;
    std::chrono::steady_clock::time_point menuOpenDeadline_{};
    HWND gameMenuOpenedByOverlay_ = nullptr;
    HWND pendingMenuRestore_ = nullptr;
    std::chrono::steady_clock::time_point menuRestoreDeadline_{};
    bool closeOnEscapeRelease_ = false;
    std::thread memoryThread_;
    std::atomic<bool> gameUpdatesNeeded_{true};
    std::mutex gameUpdateMutex_;
    std::condition_variable gameUpdateWake_;
    std::atomic<bool> shutdownCalled_{false};
};

} // namespace Core
