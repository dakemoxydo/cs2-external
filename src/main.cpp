#include "core/application/application.h"
#include "features/chams/chams.h"
#include "features/skins/glove_diagnostics.h"
#include "features/skins/knife_model.h"
#include "render/menu/player_preview.h"
#include "ui/glass.h"
#include "utils/logger.h"
#include "utils/session_log_path.h"
#include <cstdio>
#include <iostream>
#include <string_view>

int wmain(int argc, wchar_t **argv) {
    if (argc == 2 && std::wstring_view(argv[1]) == L"--diagnostic-info") {
        const auto directory=Genesis::ExecutableDirectory();
        std::cout << nlohmann::json{{"schema","cs2overlay.diagnostic-info.v1"},
            {"diagnostics_only",Features::ButterflyModel::DiagnosticsOnly()},
            {"cosmetic_writes_allowed",!Features::ButterflyModel::DiagnosticsOnly()},
            {"latest_file",(directory/"cs2overlay-gloves-debug.jsonl").string()},
            {"sample_window_seconds",30},{"screenshot_capture",false}}.dump(2) << '\n';
        return 0;
    }
    if (argc == 2 && std::wstring_view(argv[1]) == L"--self-test-chams-maps") {
        return Features::Chams::TestMapOcclusion() ? 0 : 1;
    }
    if (argc == 2 && std::wstring_view(argv[1]) == L"--self-test-skins") {
        return Render::TestSkinPreview() ? 0 : 1;
    }
    HANDLE stopEvent = nullptr;
    Genesis::OverlayPhaseChannel phases;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    if (argc == 3 && std::wstring_view(argv[1]) == L"--stop-event") {
        stopEvent = OpenEventW(SYNCHRONIZE, FALSE, argv[2]);
        if (!stopEvent) {
            std::cerr << "[main] Cannot open launcher stop event.\n";
            return 1;
        }
        if (WaitForSingleObject(stopEvent, 0) == WAIT_OBJECT_0) {
            CloseHandle(stopEvent);
            return 0;
        }
        if (phases.Open(argv[2]) != ERROR_SUCCESS) {
            std::cerr << "[main] Launcher status channel is unavailable.\n";
        }
    }

    if (stopEvent) {
        Utils::Logger::Init();
    } else {
        Utils::Logger::Init(Genesis::ExecutableDirectory() / Utils::kSessionLogName);
    }
    Features::StartGloveDiagnostics(Genesis::ExecutableDirectory());
    struct DiagnosticShutdown { ~DiagnosticShutdown() { Features::StopGloveDiagnostics(); } } diagnosticShutdown;
    Features::RecordGloveDiagnostic("execution_mode",{{"cosmetic_writes_allowed",!Features::ButterflyModel::DiagnosticsOnly()}});
    Utils::Logger::Info("Cosmetic diagnostics mode: %s",Features::ButterflyModel::DiagnosticsOnly()?"READ ONLY; cosmetic dispatch disabled":"native cosmetic dispatch enabled");
    int result = 0;
    {
        Core::Application app(stopEvent, &phases);
        if (app.Initialize()) {
            result = app.Run() ? 0 : 1;
        } else if (!stopEvent || WaitForSingleObject(stopEvent, 0) != WAIT_OBJECT_0) {
            std::cerr << "[main] Initialization failed.\n";
            phases.Publish(Genesis::OverlayPhase::RuntimeFailed);
            result = 1;
        }
    }
    if (stopEvent) {
        CloseHandle(stopEvent);
    }
    return result;
}
