#include "core/application/application.h"
#include "features/chams/chams.h"
#include "render/menu/player_preview.h"
#include <cstdio>
#include <iostream>
#include <string_view>

int wmain(int argc, wchar_t **argv) {
    if (argc == 2 && std::wstring_view(argv[1]) == L"--self-test-chams-maps") {
        return Features::Chams::TestMapOcclusion() ? 0 : 1;
    }
    if (argc == 2 && std::wstring_view(argv[1]) == L"--self-test-skins") {
        return Render::TestSkinPreview() ? 0 : 1;
    }
    HANDLE stopEvent = nullptr;
    Genesis::OverlayPhaseChannel phases;
    if (argc == 3 && std::wstring_view(argv[1]) == L"--stop-event") {
        // A launcher redirects stdout to a pipe. Publish even debug lines immediately.
        std::setvbuf(stdout, nullptr, _IONBF, 0);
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
