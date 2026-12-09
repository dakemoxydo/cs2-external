#include "core/application/application.h"
#include <cstdio>
#include <cstring>
#include <iostream>

int main(int argc, char **argv) {
    HANDLE stopEvent = nullptr;
    if (argc == 3 && std::strcmp(argv[1], "--stop-event") == 0) {
        // A launcher redirects stdout to a pipe. Publish even debug lines immediately.
        std::setvbuf(stdout, nullptr, _IONBF, 0);
        stopEvent = OpenEventA(SYNCHRONIZE, FALSE, argv[2]);
        if (!stopEvent) {
            std::cerr << "[main] Cannot open launcher stop event.\n";
            return 1;
        }
        if (WaitForSingleObject(stopEvent, 0) == WAIT_OBJECT_0) {
            CloseHandle(stopEvent);
            return 0;
        }
    }

    int result = 0;
    {
        Core::Application app(stopEvent);
        if (app.Initialize()) {
            app.Run();
        } else if (!stopEvent || WaitForSingleObject(stopEvent, 0) != WAIT_OBJECT_0) {
            std::cerr << "[main] Initialization failed.\n";
            result = 1;
        }
    }
    if (stopEvent) {
        CloseHandle(stopEvent);
    }
    return result;
}
