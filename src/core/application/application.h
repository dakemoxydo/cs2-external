#pragma once
#include "app_state.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <windows.h>

namespace Core {

class Application {
public:
    explicit Application(HANDLE stopEvent = nullptr);
    ~Application();

    bool Initialize();
    void Run();
    void Shutdown();

    AppState& GetState() { return state_; }
    const AppState& GetState() const { return state_; }

private:
    void MemoryThreadLoop();
    void RenderLoop();
    void ProcessInput(bool overlayEscapePressed);
    void CheckOffsetsUpdate();
    bool InitializeRendering();
    bool RecoverRendering();
    bool StopRequested() const;
    void SetGameUpdatesNeeded(bool needed);

    AppState state_;
    HANDLE stopEvent_;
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
