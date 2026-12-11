#include "process.h"
#include <tlhelp32.h>
#include <chrono>
#include <vector>
#include <winternl.h>
#include <memory>
#include <algorithm>
#include <cstddef>


// NtQuerySystemInformation (undocumented but stable ntdll export)
using NtQsiFunc = NTSTATUS(NTAPI *)(ULONG, PVOID, ULONG, PULONG);

// Our own struct to avoid conflicting with winternl typedefs
namespace {
struct Cs2HandleEntry {
  USHORT OwnerPid;
  USHORT CreatorBackTraceIndex;
  BYTE ObjectTypeIndex;
  BYTE Flags;
  USHORT HandleValue;
  PVOID Object;
  ACCESS_MASK GrantedAccess;
};
struct Cs2HandleInfo {
  ULONG Count;
  Cs2HandleEntry Entries[1];
};

bool IsHandleAlive(HANDLE handle) {
  if (!handle) {
    return false;
  }

  DWORD exitCode = 0;
  return GetExitCodeProcess(handle, &exitCode) != 0 && exitCode == STILL_ACTIVE;
}

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}
} // anonymous namespace

namespace Core {

std::mutex Process::s_mutex;
HANDLE Process::hProcess = nullptr;
std::atomic<DWORD> Process::processId{0};
NtReadVirtualMemoryFn Process::s_ntRvm = nullptr;
std::atomic<uint64_t> Process::s_attachGeneration{0};
std::atomic<int64_t> Process::s_lastLivenessCheckMs{0};
thread_local Process::ReadHandleCache Process::t_readCache;

Process::ReadHandleCache::~ReadHandleCache() {
  if (handle) {
    CloseHandle(handle);
    handle = nullptr;
  }
}

void Process::InvalidateReadCaches() {
  s_attachGeneration.fetch_add(1, std::memory_order_release);
}

// ─── BorrowReadHandle ───────────────────────────────────────────────────────
// Duplicate the current target handle under the lock, then release the lock
// before performing the syscall. Callers get a handle they own and must
// close it; nullptr means no live attachment. The original handle stays
// owned by Process until Detach/reattach, and DuplicateHandle keeps it
// valid for the duration of the read even if a concurrent Detach closes it.
HANDLE Process::BorrowReadHandle() {
  std::lock_guard lock(s_mutex);
  if (!hProcess) {
    return nullptr;
  }
  HANDLE dup = nullptr;
  if (!DuplicateHandle(GetCurrentProcess(), hProcess,
                       GetCurrentProcess(), &dup, 0, FALSE,
                       DUPLICATE_SAME_ACCESS)) {
    return nullptr;
  }
  return dup;
}

// ─── ResolveNtFunctions ─────────────────────────────────────────────────────
void Process::ResolveNtFunctions() {
  HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
  if (!ntdll)
    return;
  s_ntRvm = reinterpret_cast<NtReadVirtualMemoryFn>(
      GetProcAddress(ntdll, "NtReadVirtualMemory"));
}

// ─── NtRead ─────────────────────────────────────────────────────────────────
NTSTATUS Process::NtRead(void *address, void *buffer, size_t size) {
  if (!s_ntRvm)
    return (NTSTATUS)0xC000000DL;

  // Reuse this thread's private handle duplicate across reads. The cached
  // handle is rebuilt whenever the attach generation changes (detach,
  // reattach, or detected process death), so it can never outlive the
  // Process-owned handle it was duplicated from by more than one attach
  // cycle: BorrowReadHandle below refreshes it from the current live handle.
  const uint64_t generation =
      s_attachGeneration.load(std::memory_order_acquire);
  if (t_readCache.handle && t_readCache.generation == generation) {
    SIZE_T read = 0;
    const NTSTATUS status =
        s_ntRvm(t_readCache.handle, address, buffer, (SIZE_T)size, &read);
    if (status == 0 && read == size) {
      return 0;
    }
    if (status == 0) {
      return static_cast<NTSTATUS>(0x8000000DL);
    }
    // Address-space failures (unreadable entity pointers) are a normal
    // occurrence and do not imply a stale handle — return them directly.
    if (status != (NTSTATUS)0xC0000008L /* STATUS_INVALID_HANDLE */) {
      return status;
    }
    // The handle itself went bad (closed by a concurrent detach or process
    // death): drop the cached duplicate and rebuild it once from the live
    // handle.
    CloseHandle(t_readCache.handle);
    t_readCache.handle = nullptr;
  }

  HANDLE local = BorrowReadHandle();
  if (!local)
    return (NTSTATUS)0xC000000DL;

  // Remember the fresh duplicate so subsequent reads on this thread reuse it
  // instead of paying DuplicateHandle/CloseHandle every call.
  t_readCache.handle = local;
  t_readCache.generation = generation;

  SIZE_T read = 0;
  const NTSTATUS status = s_ntRvm(local, address, buffer, (SIZE_T)size, &read);

  if (status != 0 || read != size) {
    // Read failed — expected behavior for invalid entity pointers
  }
  return (status == 0 && read != size)
             ? static_cast<NTSTATUS>(0x8000000DL)
             : status;
}

HANDLE Process::OpenWriteHandle(DWORD &error, bool modelCalls) {
  std::lock_guard lock(s_mutex);
  error = ERROR_INVALID_HANDLE;
  if (!hProcess || !IsHandleAlive(hProcess)) return nullptr;
  FILETIME originalCreation{}, exit{}, kernel{}, user{};
  if (!GetProcessTimes(hProcess, &originalCreation, &exit, &kernel, &user)) {
    error = GetLastError();
    return nullptr;
  }
  HANDLE handle = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION |
      PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE |
      (modelCalls ? (PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION) : 0),
      FALSE, ::GetProcessId(hProcess));
  if (!handle) { error = GetLastError(); return nullptr; }
  FILETIME creation{};
  if (!GetProcessTimes(handle, &creation, &exit, &kernel, &user) ||
      CompareFileTime(&originalCreation, &creation) != 0 || !IsHandleAlive(handle)) {
    error = ERROR_INVALID_HANDLE;
    CloseHandle(handle);
    return nullptr;
  }
  error = ERROR_SUCCESS;
  return handle;
}

// ─── TryStealHandle ─────────────────────────────────────────────────────────
// Enumerate all handles in the system; look for one pointing to cs2.exe (by
// PID) that is owned by a trusted process, then DuplicateHandle it into our
// process.
HANDLE Process::TryStealHandle(DWORD targetPid) {
  static NtQsiFunc ntqsi = nullptr;
  if (!ntqsi) {
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    ntqsi = reinterpret_cast<NtQsiFunc>(
        GetProcAddress(ntdll, "NtQuerySystemInformation"));
  }
  if (!ntqsi)
    return nullptr;

  // Grow buffer until NtQsi fits
  ULONG bufSize = 1 << 21; // 2 MB start
  std::vector<BYTE> buf;
  NTSTATUS st;
  do {
    buf.resize(bufSize);
    ULONG retLen = 0;
    st = ntqsi(16 /*SystemHandleInformation*/, buf.data(), bufSize, &retLen);
    bufSize <<= 1;
    if (bufSize > (1u << 26)) return nullptr;
  } while (st == (NTSTATUS)0xC0000004L); // STATUS_INFO_LENGTH_MISMATCH
  if (st < 0)
    return nullptr;

  auto *info = reinterpret_cast<Cs2HandleInfo *>(buf.data());
  const ULONG maxEntries = static_cast<ULONG>(
      (buf.size() - offsetof(Cs2HandleInfo, Entries)) / sizeof(Cs2HandleEntry));
  const ULONG entryCount = (std::min)(info->Count, maxEntries);

  // Trusted process names whose handles we would steal
  const wchar_t *trusted[] = {L"steam.exe", L"steamwebhelper.exe",
                              L"gameoverlayrenderer64.exe", L"nvcontainer.exe",
                              nullptr};

  for (ULONG i = 0; i < entryCount; i++) {
    Cs2HandleEntry &e = info->Entries[i];

    if (!(e.GrantedAccess & PROCESS_VM_READ))
      continue;
    if (e.OwnerPid == GetCurrentProcessId())
      continue;
    if (e.OwnerPid == 0 || e.OwnerPid == 4)
      continue;

    HANDLE hOwner =
        OpenProcess(PROCESS_DUP_HANDLE | PROCESS_QUERY_LIMITED_INFORMATION,
                    FALSE, e.OwnerPid);
    if (!hOwner)
      continue;

    wchar_t name[MAX_PATH] = {};
    DWORD len = MAX_PATH;
    QueryFullProcessImageNameW(hOwner, 0, name, &len);

    bool ok = false;
    for (int t = 0; trusted[t]; t++)
      if (wcsstr(name, trusted[t])) {
        ok = true;
        break;
      }

    if (!ok) {
      CloseHandle(hOwner);
      continue;
    }

    HANDLE dup = nullptr;
    if (!DuplicateHandle(
            hOwner, reinterpret_cast<HANDLE>((uintptr_t)e.HandleValue),
            GetCurrentProcess(), &dup,
            PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, 0)) {
      CloseHandle(hOwner);
      continue;
    }
    CloseHandle(hOwner);

    if (::GetProcessId(dup) == targetPid) {
      return dup;
    }
    CloseHandle(dup);
  }
  return nullptr;
}

// ─── Attach ─────────────────────────────────────────────────────────────────
bool Process::Attach(const std::wstring &processName) {
  ResolveNtFunctions();

  HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (hSnap == INVALID_HANDLE_VALUE)
    return false;

  PROCESSENTRY32W entry{};
  entry.dwSize = sizeof(PROCESSENTRY32W);
  bool found = false;
  if (Process32FirstW(hSnap, &entry)) {
    do {
      if (!_wcsicmp(entry.szExeFile, processName.c_str())) {
        {
          std::lock_guard lock(s_mutex);
          processId = entry.th32ProcessID;
        }
        found = true;
        break;
      }
    } while (Process32NextW(hSnap, &entry));
  }
  CloseHandle(hSnap);
  if (!found) {
    Detach();
    return false;
  }

  HANDLE stolen = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION |
                                  PROCESS_QUERY_LIMITED_INFORMATION,
                              FALSE, entry.th32ProcessID);

  if (!stolen) {
    stolen = TryStealHandle(entry.th32ProcessID);
  }

  if (!stolen) {
    stolen = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION,
                         FALSE, entry.th32ProcessID);
  }

  if (!stolen) {
    // Attach failed: drop any stale handle from a previous session so
    // NtRead cannot keep targeting a dead process.
    {
      std::lock_guard lock(s_mutex);
      if (hProcess) {
        CloseHandle(hProcess);
        hProcess = nullptr;
      }
      processId = 0;
    }
    InvalidateReadCaches();
    return false;
  }

  {
    std::lock_guard lock(s_mutex);
    if (hProcess && hProcess != stolen) {
      CloseHandle(hProcess);
    }
    hProcess = stolen;
    processId = entry.th32ProcessID;
  }
  InvalidateReadCaches();
  return true;
}

// ─── Detach ─────────────────────────────────────────────────────────────────
void Process::Detach() {
  {
    std::lock_guard lock(s_mutex);
    if (hProcess) {
      CloseHandle(hProcess);
      hProcess = nullptr;
    }
    processId = 0;
  }
  InvalidateReadCaches();
}

DWORD Process::GetProcessId() {
  // Liveness probes are syscalls; run them at most a few times per second.
  // A dead process is detected no later than the next memory read failure,
  // so a short probe interval does not extend staleness meaningfully.
  const int64_t now = NowMs();
  int64_t last = s_lastLivenessCheckMs.load(std::memory_order_relaxed);
  const int64_t kInterval = kLivenessCheckIntervalMs;
  if (now - last >= kInterval &&
      s_lastLivenessCheckMs.compare_exchange_strong(
          last, now, std::memory_order_relaxed)) {
    HANDLE local = nullptr;
    {
      std::lock_guard lock(s_mutex);
      if (hProcess) {
        // Duplicate so the liveness syscall runs without blocking NtRead/Attach.
        if (!DuplicateHandle(GetCurrentProcess(), hProcess,
                             GetCurrentProcess(), &local, 0, FALSE,
                             DUPLICATE_SAME_ACCESS)) {
          local = nullptr;
        }
      }
    }

    if (local && !IsHandleAlive(local)) {
      // The target died: close the stale handle and clear published state.
      CloseHandle(local);
      std::lock_guard lock(s_mutex);
      if (hProcess) {
        CloseHandle(hProcess);
        hProcess = nullptr;
      }
      processId = 0;
      InvalidateReadCaches();
      return 0;
    }

    if (local) {
      CloseHandle(local);
    }
  }

  return processId.load();
}

} // namespace Core
