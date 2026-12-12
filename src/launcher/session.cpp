#include "session.h"
#include "utils/session_log_path.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <objbase.h>
#include <string_view>
#include <tlhelp32.h>
#include <utility>
#include <vector>

namespace Launcher {

namespace {

struct CloseLocalHandle {
    void operator()(void *handle) const { CloseHandle(handle); }
};
using LocalHandle = std::unique_ptr<void, CloseLocalHandle>;

constexpr DWORD kImagePathCapacity = 32768;
constexpr LONGLONG kLogHistory = 512 * 1024;
constexpr DWORD kLogReaderShare = FILE_SHARE_READ | FILE_SHARE_WRITE;

size_t LogTailStart(std::string_view text, size_t minimum) {
    const auto newline = text.find('\n', minimum);
    if (newline != std::string_view::npos) return newline + 1;
    while (minimum < text.size() && (static_cast<unsigned char>(text[minimum]) & 0xC0) == 0x80)
        ++minimum;
    return minimum;
}

DWORD ResolveProgramPath(const std::filesystem::path &program, std::wstring &path) {
    const HANDLE file = CreateFileW(program.c_str(), FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return GetLastError();
    }

    const LocalHandle owner(file);
    path.resize(kImagePathCapacity);
    const DWORD size = GetFinalPathNameByHandleW(file, path.data(), kImagePathCapacity,
                                                FILE_NAME_NORMALIZED | VOLUME_NAME_NT);
    if (!size) {
        return GetLastError();
    }
    if (size >= kImagePathCapacity) {
        return ERROR_FILENAME_EXCED_RANGE;
    }
    path.resize(size);
    return ERROR_SUCCESS;
}

std::wstring LeaseName(const std::wstring &path) {
    std::wstring folded(path.size(), L'\0');
    const auto length = static_cast<int>(path.size());
    if (!LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE, path.data(), length,
                       folded.data(), length, nullptr, nullptr, 0)) {
        folded = path;
    }
    std::uint64_t hash = 14695981039346656037ull;
    for (const wchar_t code : folded) {
        hash ^= static_cast<std::uint16_t>(code);
        hash *= 1099511628211ull;
    }
    return L"Local\\Genesis.OverlayLease." + std::to_wstring(hash);
}

bool MatchesImage(HANDLE process, const std::wstring &imagePath, std::wstring &buffer) {
    DWORD length = kImagePathCapacity;
    return QueryFullProcessImageNameW(process, PROCESS_NAME_NATIVE, buffer.data(), &length) &&
           CompareStringOrdinal(buffer.data(), static_cast<int>(length), imagePath.data(),
                                static_cast<int>(imagePath.size()), TRUE) == CSTR_EQUAL;
}

DWORD StopPreviousOverlays(const std::wstring &imagePath, unsigned int &stopped) {
    DWORD session = 0;
    if (!ProcessIdToSessionId(GetCurrentProcessId(), &session)) {
        return GetLastError();
    }

    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return GetLastError();
    }
    const LocalHandle owner(snapshot);
    std::wstring buffer(kImagePathCapacity, L'\0');
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    BOOL found = Process32FirstW(snapshot, &entry);
    for (; found; found = Process32NextW(snapshot, &entry)) {
        const DWORD pid = entry.th32ProcessID;
        DWORD candidateSession = 0;
        if (pid == GetCurrentProcessId() ||
            !ProcessIdToSessionId(pid, &candidateSession) || candidateSession != session) {
            continue;
        }
        const LocalHandle candidate(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE,
                                                FALSE, pid));
        if (!candidate || !MatchesImage(candidate.get(), imagePath, buffer) ||
            WaitForSingleObject(candidate.get(), 0) == WAIT_OBJECT_0) {
            continue;
        }

        const LocalHandle target(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE |
                                             PROCESS_TERMINATE, FALSE, pid));
        if (!target) {
            const DWORD error = GetLastError();
            if (WaitForSingleObject(candidate.get(), 0) == WAIT_OBJECT_0) continue;
            return error;
        }
        // Verify the exact image with the same handle used to stop it.
        if (!MatchesImage(target.get(), imagePath, buffer)) {
            if (WaitForSingleObject(candidate.get(), 0) == WAIT_OBJECT_0) continue;
            return ERROR_INVALID_DATA;
        }
        const bool sentStop = TerminateProcess(target.get(), ERROR_CANCELLED) != FALSE;
        const DWORD stopError = sentStop ? ERROR_SUCCESS : GetLastError();
        const DWORD wait = WaitForSingleObject(target.get(), 3000);
        if (wait != WAIT_OBJECT_0) {
            return stopError != ERROR_SUCCESS ? stopError :
                   wait == WAIT_TIMEOUT ? ERROR_TIMEOUT : GetLastError();
        }
        ++stopped;
    }
    const DWORD error = GetLastError();
    return error == ERROR_NO_MORE_FILES ? ERROR_SUCCESS : error;
}

DWORD SpawnInJob(const std::filesystem::path &program, std::wstring &command,
                 HANDLE job, HANDLE logOutput, HANDLE input, PROCESS_INFORMATION &process) {
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 2, 0, &size);
    if (!size) {
        return GetLastError();
    }

    std::vector<std::byte> storage(size);
    auto *attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!InitializeProcThreadAttributeList(attributes, 2, 0, &size)) {
        return GetLastError();
    }

    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = input;
    startup.StartupInfo.hStdOutput = logOutput;
    startup.StartupInfo.hStdError = logOutput;
    startup.lpAttributeList = attributes;
    HANDLE inherited[]{logOutput, input};
    DWORD error = ERROR_SUCCESS;
    if (!UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST,
                                   &job, sizeof(job), nullptr, nullptr) ||
        !UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                   inherited, sizeof(inherited), nullptr, nullptr) ||
        !CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, TRUE,
                        EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW | CREATE_SUSPENDED,
                        nullptr, program.parent_path().c_str(), &startup.StartupInfo, &process)) {
        error = GetLastError();
    }
    DeleteProcThreadAttributeList(attributes);
    return error;
}

} // namespace

Session::~Session() {
    if (Running()) {
        SetEvent(stopEvent_);
        WaitForSingleObject(process_, kShutdownTimeoutMs);
    }
    Release();
}

void Session::LoadLastLog(const std::filesystem::path &program) {
    if (Running()) return;
    const auto path = program.parent_path() / Utils::kSessionLogName;
    const HANDLE reader = CreateFileW(path.c_str(), GENERIC_READ, kLogReaderShare,
                                     nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (reader == INVALID_HANDLE_VALUE) return;
    log_.clear();
    logOffset_ = 0;
    logReader_ = reader;
    ReadLog();
    CloseHandle(logReader_);
    logReader_ = nullptr;
}

bool Session::Start(const std::filesystem::path &program) {
    Poll();
    if (Running()) {
        return false;
    }
    phase_ = Genesis::OverlayPhase::Starting;

    std::wstring imagePath;
    if (const DWORD error = ResolveProgramPath(program, imagePath); error != ERROR_SUCCESS) {
        Error("Не удалось определить путь к оверлею", error);
        return false;
    }

    launchLease_ = CreateEventW(nullptr, TRUE, FALSE, LeaseName(imagePath).c_str());
    const DWORD leaseError = GetLastError();
    if (!launchLease_ || leaseError == ERROR_ALREADY_EXISTS) {
        Error(leaseError == ERROR_ALREADY_EXISTS ? "Оверлей уже запущен другим лаунчером"
                                                 : "Не удалось заблокировать параллельный запуск",
              leaseError);
        Release();
        return false;
    }

    unsigned int stopped = 0;
    if (const DWORD error = StopPreviousOverlays(imagePath, stopped); error != ERROR_SUCCESS) {
        Error("Не удалось очистить предыдущий сеанс", error);
        Release();
        return false;
    }

    GUID id{};
    if (const HRESULT result = CoCreateGuid(&id); FAILED(result)) {
        Error("Не удалось создать токен сеанса", static_cast<DWORD>(result));
        Release();
        return false;
    }
    wchar_t token[40]{};
    StringFromGUID2(id, token, static_cast<int>(std::size(token)));
    const std::wstring eventName = std::wstring(L"Local\\Genesis.Stop.") + token;
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, eventName.c_str());
    if (!stopEvent_) {
        Error("Не удалось создать событие остановки", GetLastError());
        Release();
        return false;
    }
    if (const DWORD error = phaseChannel_.Create(eventName); error != ERROR_SUCCESS) {
        Error("Не удалось создать канал состояния", error);
        Release();
        return false;
    }
    phaseChannel_.Publish(phase_);

    job_ = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job_ || !SetInformationJobObject(job_, JobObjectExtendedLimitInformation,
                                          &limits, sizeof(limits))) {
        Error("Не удалось создать группу процессов оверлея", GetLastError());
        Release();
        return false;
    }

    SECURITY_ATTRIBUTES inheritable{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    const auto logPath = program.parent_path() / Utils::kSessionLogName;
    const HANDLE writer = CreateFileW(logPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                     &inheritable, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (writer == INVALID_HANDLE_VALUE) {
        Error("Не удалось открыть журнал сеанса для записи", GetLastError());
        Release();
        return false;
    }
    LocalHandle logOutput(writer);
    const HANDLE reader = CreateFileW(logPath.c_str(), GENERIC_READ, kLogReaderShare,
                                     nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (reader == INVALID_HANDLE_VALUE) {
        Error("Не удалось открыть журнал сеанса для чтения", GetLastError());
        Release();
        return false;
    }
    logReader_ = reader;
    const HANDLE input = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                     &inheritable, OPEN_EXISTING, 0, nullptr);
    if (input == INVALID_HANDLE_VALUE) {
        Error("Не удалось открыть стандартный ввод оверлея", GetLastError());
        Release();
        return false;
    }
    const LocalHandle inputOwner(input);

    // The launcher alone owns the job handle. Windows assigns the child to it
    // at creation, before the child can run or start other processes.
    std::wstring command = L"\"" + program.wstring() + L"\" --stop-event " + eventName;
    PROCESS_INFORMATION process{};
    if (const DWORD error = SpawnInJob(program, command, job_, logOutput.get(), input, process);
        error != ERROR_SUCCESS) {
        Error("Не удалось запустить cs2overlay.exe в группе процессов", error);
        Release();
        return false;
    }
    process_ = process.hProcess;
    pid_ = process.dwProcessId;
    // Both child streams share the writer. Truncate only after the new
    // process exists and before its first output.
    if (!SetEndOfFile(logOutput.get())) {
        const DWORD error = GetLastError();
        CloseHandle(process.hThread);
        Error("Не удалось начать новый журнал сеанса", error);
        Release();
        return false;
    }
    log_.clear();
    logOffset_ = 0;
    if (stopped) {
        const auto line = "[Genesis] Закрыто старых процессов: " + std::to_string(stopped) + "\r\n";
        const auto length = static_cast<DWORD>(line.size());
        DWORD written = 0;
        const BOOL saved = WriteFile(logOutput.get(), line.data(), length, &written, nullptr);
        if (!saved || written != length) {
            const DWORD error = saved ? ERROR_WRITE_FAULT : GetLastError();
            CloseHandle(process.hThread);
            Error("Не удалось записать начало журнала сеанса", error);
            Release();
            return false;
        }
    }
    logOutput.reset();
    const DWORD resumed = ResumeThread(process.hThread);
    const DWORD resumeError = resumed == static_cast<DWORD>(-1) ? GetLastError() : ERROR_SUCCESS;
    CloseHandle(process.hThread);
    if (resumeError != ERROR_SUCCESS) {
        Error("Не удалось запустить поток оверлея", resumeError);
        Release();
        return false;
    }
    SetStatus(StatusTone::Pending, "Запускаем оверлей…");
    return true;
}

void Session::Stop() {
    if (!Running() || Stopping()) {
        return;
    }
    SetStatus(StatusTone::Pending, "Останавливаем оверлей…");
    stopDeadline_ = Clock::now() + std::chrono::milliseconds(kShutdownTimeoutMs);
    if (!SetEvent(stopEvent_)) {
        Error("Не удалось отправить сигнал остановки", GetLastError());
    }
}

bool Session::Poll() {
    if (!Running()) {
        return false;
    }

    bool updated = ReadLog();
    const bool overlayExited = WaitForSingleObject(process_, 0) == WAIT_OBJECT_0;
    if (!Stopping() && !terminatingJob_) updated |= ReadPhase();
    const bool timedOut = stopDeadline_ && Clock::now() >= *stopDeadline_;
    if (!overlayExited && !timedOut && !terminatingJob_) {
        return updated;
    }

    JOBOBJECT_BASIC_ACCOUNTING_INFORMATION members{};
    if (job_ && !QueryInformationJobObject(job_, JobObjectBasicAccountingInformation,
                                           &members, sizeof(members), nullptr)) {
        // Closing the last handle still kills the group if querying it fails.
        Error("Windows закрывает группу процессов оверлея", GetLastError());
        CloseHandle(job_);
        job_ = nullptr;
        terminatingJob_ = true;
        forced_ = forced_ || !overlayExited;
        return true;
    }

    if (members.ActiveProcesses != 0 && !terminatingJob_) {
        forced_ = !overlayExited;
        terminatingJob_ = true;
        if (!TerminateJobObject(job_, ERROR_CANCELLED)) {
            Error("Windows закрывает группу процессов оверлея", GetLastError());
            CloseHandle(job_);
            job_ = nullptr;
        }
        return true;
    }

    if (overlayExited && members.ActiveProcesses == 0) {
        ReadLog();
        DWORD code = 0;
        if (!GetExitCodeProcess(process_, &code)) {
            Error("Не удалось прочитать код выхода", GetLastError());
        } else if (forced_) {
            SetStatus(StatusTone::Neutral, "Оверлей выгружен принудительно");
        } else if (code != 0) {
            const auto finalPhase = phaseChannel_.Read();
            if (finalPhase == Genesis::OverlayPhase::GraphicsFailed ||
                finalPhase == Genesis::OverlayPhase::RuntimeFailed) {
                SetPhaseStatus(finalPhase);
                statusDetail_ += " Код: " + std::to_string(code) + ".";
            } else {
                Error("Оверлей завершился с ошибкой", code);
            }
        } else {
            SetStatus(StatusTone::Neutral, "Оверлей выгружен");
        }
        Release();
        return true;
    }

    return updated;
}

bool Session::ReadPhase() {
    const auto phase = phaseChannel_.Read();
    if (phase == phase_) return false;
    SetPhaseStatus(phase);
    return true;
}

void Session::SetPhaseStatus(Genesis::OverlayPhase phase) {
    using Genesis::OverlayPhase;
    phase_ = phase;
    switch (phase) {
    case OverlayPhase::Starting:
        SetStatus(StatusTone::Pending, "Запускаем оверлей…");
        break;
    case OverlayPhase::WaitingForWindow:
        SetStatus(StatusTone::Pending, "Ожидаем окно CS2", "Откройте или разверните CS2.");
        break;
    case OverlayPhase::PreparingGraphics:
        SetStatus(StatusTone::Pending, "Подготовка графики");
        break;
    case OverlayPhase::Ready:
        SetStatus(StatusTone::Ready, "Оверлей готов", "Откройте меню клавишей Insert.");
        break;
    case OverlayPhase::RecoveringGraphics:
        SetStatus(StatusTone::Pending, "Восстанавливаем графику…");
        break;
    case OverlayPhase::GraphicsError:
        SetStatus(StatusTone::Error, "Ошибка графики", "Повторяем инициализацию оверлея.");
        break;
    case OverlayPhase::GraphicsFailed:
        SetStatus(StatusTone::Error, "Ошибка графики", "Не удалось восстановить рендер.");
        break;
    case OverlayPhase::RuntimeFailed:
        SetStatus(StatusTone::Error, "Ошибка оверлея", "Сеанс завершился из-за ошибки.");
        break;
    }
}

bool Session::ReadLog() {
    if (!logReader_) return false;
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(logReader_, &size) || size.QuadPart == logOffset_) return false;
    const LONGLONG offset = size.QuadPart < logOffset_ ? 0 : logOffset_;
    const LONGLONG start = std::max(offset, size.QuadPart - kLogHistory);
    LARGE_INTEGER position{};
    position.QuadPart = start;
    if (!SetFilePointerEx(logReader_, position, nullptr, FILE_BEGIN)) return false;

    std::string added(static_cast<size_t>(size.QuadPart - start), '\0');
    DWORD read = 0;
    if (!added.empty() &&
        !ReadFile(logReader_, added.data(), static_cast<DWORD>(added.size()), &read, nullptr))
        return false;
    added.resize(read);
    if (start != logOffset_) log_.clear();
    log_.append(added, start > offset ? LogTailStart(added, 0) : 0, std::string::npos);
    logOffset_ = start + read;
    if (log_.size() > static_cast<size_t>(kLogHistory))
        log_.erase(0, LogTailStart(log_, log_.size() - static_cast<size_t>(kLogHistory)));
    return true;
}

void Session::Release() {
    phaseChannel_.Reset();
    if (job_) {
        CloseHandle(job_);
        job_ = nullptr;
    }
    if (process_) {
        CloseHandle(process_);
        process_ = nullptr;
    }
    if (stopEvent_) {
        CloseHandle(stopEvent_);
        stopEvent_ = nullptr;
    }
    if (launchLease_) {
        CloseHandle(launchLease_);
        launchLease_ = nullptr;
    }
    if (logReader_) {
        CloseHandle(logReader_);
        logReader_ = nullptr;
    }
    logOffset_ = 0;
    pid_ = 0;
    forced_ = false;
    terminatingJob_ = false;
    stopDeadline_.reset();
}

void Session::Error(const char *action, DWORD code) {
    SetStatus(StatusTone::Error, Running() ? "Ошибка сеанса" : "Ошибка запуска",
              std::string(action) + " (код " + std::to_string(code) + ")");
}

void Session::SetStatus(StatusTone tone, const char *title, std::string detail) {
    tone_ = tone;
    status_ = title;
    statusDetail_ = std::move(detail);
}

} // namespace Launcher
