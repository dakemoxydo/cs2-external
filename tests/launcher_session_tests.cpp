#include "launcher/chrome.h"
#include "launcher/session.h"
#include "utils/session_log_path.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <string_view>
#include <thread>

namespace {

using namespace std::chrono_literals;

struct HandleCloser {
    void operator()(void *handle) const { CloseHandle(handle); }
};
using Handle = std::unique_ptr<void, HandleCloser>;

std::wstring MappingName(DWORD owner) {
    return L"Local\\Genesis.Test.Process." + std::to_wstring(owner);
}

Handle PublishPid(DWORD pid) {
    Handle mapping(CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE,
        0, sizeof(LONG), MappingName(GetCurrentProcessId()).c_str()));
    if (!mapping) return {};
    auto *value = static_cast<volatile LONG *>(MapViewOfFile(mapping.get(), FILE_MAP_WRITE, 0, 0, sizeof(LONG)));
    if (!value) return {};
    InterlockedExchange(value, static_cast<LONG>(pid));
    UnmapViewOfFile(const_cast<LONG *>(value));
    return mapping;
}

Handle OpenPublishedProcess(DWORD owner, DWORD *publishedPid = nullptr) {
    const auto deadline = std::chrono::steady_clock::now() + 4s;
    while (std::chrono::steady_clock::now() < deadline) {
        const auto name = MappingName(owner);
        Handle mapping(OpenFileMappingW(FILE_MAP_WRITE, FALSE, name.c_str()));
        if (mapping) {
            auto *value = static_cast<volatile LONG *>(MapViewOfFile(mapping.get(), FILE_MAP_WRITE, 0, 0, sizeof(LONG)));
            if (value) {
                const auto pid = static_cast<DWORD>(InterlockedCompareExchange(value, 0, 0));
                UnmapViewOfFile(const_cast<LONG *>(value));
                if (pid) {
                    if (publishedPid) *publishedPid = pid;
                    return Handle(OpenProcess(SYNCHRONIZE, FALSE, pid));
                }
            }
        }
        std::this_thread::sleep_for(10ms);
    }
    return {};
}

bool SpawnFixture(const std::filesystem::path &program, const wchar_t *arg,
                  PROCESS_INFORMATION &process) {
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    std::wstring command = L"\"" + program.wstring() + L"\" " + arg;
    if (!CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) {
        return false;
    }
    CloseHandle(process.hThread);
    return true;
}

bool WaitUntilUnloaded(Launcher::Session &session, std::chrono::seconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (session.Running() && std::chrono::steady_clock::now() < deadline) {
        session.Poll();
        std::this_thread::sleep_for(10ms);
    }
    return !session.Running() && !session.Stopping();
}

bool WaitForLiveLog(Launcher::Session &session) {
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    const auto output = "stdout pid=" + std::to_string(session.Pid());
    while (session.Running() && std::chrono::steady_clock::now() < deadline) {
        session.Poll();
        if (session.Log().find(output) != std::string::npos &&
            session.Log().find("stderr ready") != std::string::npos) {
            return session.Running();
        }
        std::this_thread::sleep_for(10ms);
    }
    return false;
}

bool WaitForPhase(Launcher::Session &session, Genesis::OverlayPhase phase, Launcher::StatusTone tone) {
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (session.Running() && std::chrono::steady_clock::now() < deadline) {
        session.Poll();
        if (session.Phase() == phase && session.Tone() == tone) return session.Running();
        std::this_thread::sleep_for(10ms);
    }
    return false;
}

bool TestStatus(const std::filesystem::path &program) {
    using Genesis::OverlayPhase;
    using Launcher::StatusTone;
    Launcher::Session session;
    SetEnvironmentVariableW(L"GENESIS_TEST_PHASES", L"1");
    const bool started = session.Start(program);
    SetEnvironmentVariableW(L"GENESIS_TEST_PHASES", nullptr);
    if (!started || session.Tone() != StatusTone::Pending || !session.StatusDetail().empty() ||
        !WaitForPhase(session, OverlayPhase::WaitingForWindow, StatusTone::Pending)) return false;

    const auto stepName = MappingName(session.Pid()) + L".Phase";
    const Handle step(OpenEventW(EVENT_MODIFY_STATE, FALSE, stepName.c_str()));
    if (!step || !SetEvent(step.get()) || !WaitForPhase(session, OverlayPhase::Ready, StatusTone::Ready) ||
        !SetEvent(step.get()) || !WaitForPhase(session, OverlayPhase::WaitingForWindow, StatusTone::Pending) ||
        !SetEvent(step.get()) || !WaitForPhase(session, OverlayPhase::GraphicsError, StatusTone::Error)) {
        return false;
    }
    return SetEvent(step.get()) && WaitUntilUnloaded(session, 4s) &&
           session.Phase() == OverlayPhase::GraphicsFailed && session.Tone() == StatusTone::Error &&
           session.StatusDetail().find("17") != std::string::npos;
}

bool TestOwnerExit(const std::filesystem::path &program, const std::filesystem::path &overlayProgram) {
    PROCESS_INFORMATION process{};
    const auto args = L"--test-owner \"" + overlayProgram.wstring() + L"\"";
    if (!SpawnFixture(program, args.c_str(), process)) return false;
    Handle owner(process.hProcess);
    DWORD overlayPid = 0;
    Handle overlay = OpenPublishedProcess(process.dwProcessId, &overlayPid);
    Handle descendant = overlay ? OpenPublishedProcess(overlayPid) : Handle{};
    const bool terminated = TerminateProcess(owner.get(), ERROR_CANCELLED) != FALSE;
    if (!overlay || !descendant || !terminated) return false;

    const HANDLE handles[] = {owner.get(), overlay.get(), descendant.get()};
    return WaitForMultipleObjects(3, handles, TRUE, 4000) == WAIT_OBJECT_0;
}

struct OverlayFixture {
    std::filesystem::path program;

    ~OverlayFixture() {
        std::error_code error;
        std::filesystem::remove(program, error);
        std::filesystem::remove(program.parent_path() / Utils::kSessionLogName, error);
        std::filesystem::remove(program.parent_path(), error);
    }
};

std::string ReadSessionFile(const std::filesystem::path &program) {
    std::ifstream file(program.parent_path() / Utils::kSessionLogName, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

struct TestProcess {
    Handle handle;

    ~TestProcess() {
        if (handle && WaitForSingleObject(handle.get(), 0) == WAIT_TIMEOUT) {
            TerminateProcess(handle.get(), ERROR_CANCELLED);
            WaitForSingleObject(handle.get(), 4000);
        }
    }
};

} // namespace

int main(int argc, char **argv) {
    const auto program = std::filesystem::absolute(argv[0]);
    if (argc == 2 && std::string_view(argv[1]) == "--test-descendant") {
        Sleep(35000);
        return 0;
    }
    if (argc == 3 && std::string_view(argv[1]) == "--test-owner") {
        Launcher::Session session;
        if (!session.Start(std::filesystem::path(argv[2]))) return 4;
        auto mapping = PublishPid(session.Pid());
        if (!mapping) return 5;
        Sleep(35000);
        return 0;
    }
    if (argc == 3 && std::string_view(argv[1]) == "--stop-event") {
        Handle event(OpenEventA(SYNCHRONIZE, FALSE, argv[2]));
        if (!event) return 2;
        PROCESS_INFORMATION process{};
        if (!SpawnFixture(program, L"--test-descendant", process)) return 6;
        Handle descendant(process.hProcess);
        auto mapping = PublishPid(process.dwProcessId);
        if (!mapping) return 7;
        const auto token = std::string_view(argv[2]);
        Genesis::OverlayPhaseChannel phase;
        if (phase.Open(std::wstring(token.begin(), token.end())) != ERROR_SUCCESS) return 8;
        if (GetEnvironmentVariableW(L"GENESIS_TEST_PHASES", nullptr, 0)) {
            using Genesis::OverlayPhase;
            const auto stepName = MappingName(GetCurrentProcessId()) + L".Phase";
            const Handle step(CreateEventW(nullptr, FALSE, FALSE, stepName.c_str()));
            if (!step) return 9;
            const HANDLE handles[]{event.get(), step.get()};
            phase.Publish(OverlayPhase::WaitingForWindow);
            for (const auto next : {OverlayPhase::Ready, OverlayPhase::WaitingForWindow,
                                    OverlayPhase::GraphicsError, OverlayPhase::GraphicsFailed}) {
                const DWORD wait = WaitForMultipleObjects(2, handles, FALSE, 5000);
                if (wait == WAIT_OBJECT_0) return 0;
                if (wait != WAIT_OBJECT_0 + 1) return 10;
                phase.Publish(next);
            }
            return 17;
        }
        std::printf("stdout pid=%lu\n", GetCurrentProcessId());
        std::fflush(stdout);
        std::fputs("stderr ready\n", stderr);
        if (GetEnvironmentVariableW(L"GENESIS_TEST_LONG_LOG", nullptr, 0)) {
            const auto payload = std::string(1024, 'x') + '\n';
            std::fputs("first retained disk line\n", stdout);
            for (int i = 0; i < 520; ++i) std::fputs(payload.c_str(), stdout);
            std::fputs("last live disk line\n", stdout);
            std::fflush(stdout);
        }
        if (GetEnvironmentVariableW(L"GENESIS_TEST_HANG_OVERLAY", nullptr, 0)) {
            Sleep(35000);
            return 0;
        }
        if (WaitForSingleObject(event.get(), 5000) != WAIT_OBJECT_0) return 3;
        std::fputs("last log line\n", stdout);
        return 0;
    }

    using Launcher::Chrome::HitTest;
    const SIZE size{760, 510};
    const POINT border{8, 8};
    if (HitTest({2, 2}, size, border, 1.0f, false) != HTTOPLEFT ||
        HitTest({755, 505}, size, border, 1.0f, false) != HTBOTTOMRIGHT ||
        HitTest({250, 22}, size, border, 1.0f, false) != HTCAPTION ||
        HitTest({742, 22}, size, border, 1.0f, false) != HTCLIENT ||
        HitTest({2, 200}, size, border, 1.0f, true) != HTCLIENT ||
        HitTest({250, 4}, size, border, 1.0f, true) != HTCAPTION ||
        HitTest({400, 68}, {1140, 765}, {12, 12}, 1.5f, false) != HTCAPTION ||
        HitTest({1000, 68}, {1140, 765}, {12, 12}, 1.5f, false) != HTCLIENT) {
        std::puts("Custom caption hit testing failed");
        return 1;
    }

    const auto temp = program.parent_path();
    const auto suffix = std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64());
    const OverlayFixture fixture{temp / (L"overlay-test-" + suffix) / "cs2overlay.exe"};
    const OverlayFixture otherFixture{temp / (L"other-overlay-test-" + suffix) / "cs2overlay.exe"};
    for (const auto &path : {fixture.program, otherFixture.program}) {
        std::filesystem::create_directory(path.parent_path());
        std::filesystem::copy_file(program, path);
    }
    const auto &overlayProgram = fixture.program;
    Launcher::Session session;
    if (session.Start(temp / "missing-launcher-test.exe") || session.Running()) {
        std::puts("Missing executable was treated as running");
        return 1;
    }

    PROCESS_INFORMATION previousProcess{}, otherProcess{};
    if (!SpawnFixture(otherFixture.program, L"--test-descendant", otherProcess)) return 1;
    const TestProcess other{Handle(otherProcess.hProcess)};
    if (!SpawnFixture(overlayProgram, L"--test-descendant", previousProcess)) return 1;
    const TestProcess previous{Handle(previousProcess.hProcess)};
    if (!session.Start(overlayProgram) ||
        WaitForSingleObject(previous.handle.get(), 0) != WAIT_OBJECT_0 ||
        WaitForSingleObject(other.handle.get(), 0) != WAIT_TIMEOUT) {
        std::puts("Startup did not replace only the exact old executable");
        return 1;
    }
    Launcher::Session competitor;
    const Handle activeOverlay(OpenProcess(SYNCHRONIZE, FALSE, session.Pid()));
    if (competitor.Start(overlayProgram) || !activeOverlay ||
        WaitForSingleObject(activeOverlay.get(), 0) != WAIT_TIMEOUT) {
        std::puts("A second launcher replaced a protected active session");
        return 1;
    }
    session.Stop();
    if (!WaitUntilUnloaded(session, 4s)) return 1;

    if (!TestStatus(overlayProgram)) {
        std::puts("Overlay readiness or graphics error was not reported by its session");
        return 1;
    }

    std::string previousOutput;
    for (int cycle = 0; cycle < 2; ++cycle) {
        if (!session.Start(overlayProgram) || session.Pid() == 0 || !session.Log().empty() ||
            session.Phase() != Genesis::OverlayPhase::Starting ||
            session.Start(overlayProgram)) {
            std::puts("Start failed or launched a duplicate");
            return 1;
        }
        if (!WaitForLiveLog(session) ||
            session.Log().find("last log line") != std::string::npos) {
            std::puts("Live log was missing or contained data from the preceding launch");
            return 1;
        }
        const auto ownOutput = "stdout pid=" + std::to_string(session.Pid());
        const auto disk = ReadSessionFile(overlayProgram);
        if (disk.find(ownOutput) == std::string::npos || disk.find("stderr ready") == std::string::npos ||
            disk.find("last log line") != std::string::npos ||
            (!previousOutput.empty() && disk.find(previousOutput) != std::string::npos)) {
            std::puts("Session file did not replace the previous run or record both streams live");
            return 1;
        }
        const Handle overlay(OpenProcess(SYNCHRONIZE, FALSE, session.Pid()));
        const auto descendant = OpenPublishedProcess(session.Pid());
        session.Stop();
        if (!overlay || !descendant || !session.Stopping() ||
            !WaitUntilUnloaded(session, 4s) || session.Status() != "Оверлей выгружен" ||
            session.Log().find("last log line") == std::string::npos ||
            WaitForSingleObject(overlay.get(), 0) != WAIT_OBJECT_0 ||
            WaitForSingleObject(descendant.get(), 0) != WAIT_OBJECT_0) {
            std::puts("Unload did not finish the whole group");
            return 1;
        }
        if (ReadSessionFile(overlayProgram).find("last log line") == std::string::npos) {
            std::puts("Session file lost the shutdown output");
            return 1;
        }
        previousOutput = ownOutput;
    }

    SetEnvironmentVariableW(L"GENESIS_TEST_LONG_LOG", L"1");
    const bool longSession = session.Start(overlayProgram);
    SetEnvironmentVariableW(L"GENESIS_TEST_LONG_LOG", nullptr);
    if (!longSession) return 1;
    const auto logDeadline = std::chrono::steady_clock::now() + 4s;
    while (session.Log().find("last live disk line") == std::string::npos &&
           std::chrono::steady_clock::now() < logDeadline) {
        session.Poll();
        Sleep(10);
    }
    session.Stop();
    if (!WaitUntilUnloaded(session, 4s)) return 1;
    const auto fullLog = ReadSessionFile(overlayProgram);
    Launcher::Session reopened;
    reopened.LoadLastLog(overlayProgram);
    if (fullLog.find("first retained disk line") == std::string::npos ||
        fullLog.find("last live disk line") == std::string::npos ||
        reopened.Log().find("last log line") == std::string::npos ||
        reopened.Log().find("first retained disk line") != std::string::npos) {
        std::puts("Reloaded history did not retain the last session and the full file");
        return 1;
    }

    Handle overlayOnClose;
    Handle descendantOnClose;
    {
        Launcher::Session closingSession;
        if (!closingSession.Start(overlayProgram)) return 1;
        overlayOnClose.reset(OpenProcess(SYNCHRONIZE, FALSE, closingSession.Pid()));
        descendantOnClose = OpenPublishedProcess(closingSession.Pid());
    }
    if (!overlayOnClose || !descendantOnClose ||
        WaitForSingleObject(overlayOnClose.get(), 4000) != WAIT_OBJECT_0 ||
        WaitForSingleObject(descendantOnClose.get(), 4000) != WAIT_OBJECT_0) {
        std::puts("Closing a session without manual unload left processes running");
        return 1;
    }

    SetEnvironmentVariableW(L"GENESIS_TEST_HANG_OVERLAY", L"1");
    const bool started = session.Start(overlayProgram);
    SetEnvironmentVariableW(L"GENESIS_TEST_HANG_OVERLAY", nullptr);
    if (!started) return 1;
    const Handle stuckOverlay(OpenProcess(SYNCHRONIZE, FALSE, session.Pid()));
    const auto stuckDescendant = OpenPublishedProcess(session.Pid());
    session.Stop();
    if (!stuckOverlay || !stuckDescendant || !WaitUntilUnloaded(session, 16s) ||
        session.Status() != "Оверлей выгружен принудительно" ||
        WaitForSingleObject(stuckOverlay.get(), 0) != WAIT_OBJECT_0 ||
        WaitForSingleObject(stuckDescendant.get(), 0) != WAIT_OBJECT_0) {
        std::puts("Timeout did not finish the whole group");
        return 1;
    }

    if (!TestOwnerExit(program, overlayProgram)) {
        std::puts("Owner termination left the overlay or its descendant running");
        return 1;
    }
    return 0;
}
