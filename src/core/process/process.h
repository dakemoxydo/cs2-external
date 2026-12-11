#pragma once
#include <string>
#include <windows.h>
#include <winternl.h>
#include <atomic>
#include <cstdint>
#include <mutex>


namespace Core {

// Signature of NtReadVirtualMemory (from ntdll)
using NtReadVirtualMemoryFn = NTSTATUS(NTAPI *)(HANDLE ProcessHandle,
                                                PVOID BaseAddress, PVOID Buffer,
                                                SIZE_T NumberOfBytesToRead,
                                                PSIZE_T NumberOfBytesRead);

class Process {
public:
  static bool Attach(const std::wstring &processName);
  static void Detach();
  static DWORD GetProcessId();
  // Caller owns this explicit write handle. Never borrow another process's
  // handle for writes; verify creation time against the read attachment.
  static HANDLE OpenWriteHandle(DWORD &error, bool modelCalls = false);

  /// Direct NtReadVirtualMemory call (replaces ReadProcessMemory).
  /// Returns NTSTATUS: 0 (STATUS_SUCCESS) on success, error code on failure.
  static NTSTATUS NtRead(void *address, void *buffer, size_t size);

private:
  static std::mutex s_mutex;
  static HANDLE hProcess;
  static std::atomic<DWORD> processId;
  static NtReadVirtualMemoryFn s_ntRvm;

  /// Per-thread cache of a duplicated read handle. Duplicating and closing
  /// a handle around every single read added two kernel calls per memory
  /// read, which dominated CPU usage at high UPS with hundreds of reads per
  /// update. Threads reuse their private duplicate until the attach
  /// generation changes (attach, detach, or detected process death).
  struct ReadHandleCache {
    HANDLE handle = nullptr;
    uint64_t generation = 0;
    ~ReadHandleCache();
  };
  static thread_local ReadHandleCache t_readCache;
  static std::atomic<uint64_t> s_attachGeneration;

  /// Liveness probes (handle duplication + GetExitCodeProcess) are expensive
  /// and are rate-limited instead of running on every call. Failed reads
  /// already surface process death immediately through their NTSTATUS.
  static std::atomic<int64_t> s_lastLivenessCheckMs;
  static constexpr int64_t kLivenessCheckIntervalMs = 250;

  /// Duplicate the live target handle under the lock so callers can perform
  /// syscalls without holding the global mutex. Caller owns and closes it.
  static HANDLE BorrowReadHandle();

  /// Try to steal a handle to targetPid from trusted processes (Steam etc.)
  static HANDLE TryStealHandle(DWORD targetPid);

  /// Resolve ntdll exports once.
  static void ResolveNtFunctions();

  /// Bump the attach generation so every thread's cached read handle is
  /// rebuilt against the new process handle.
  static void InvalidateReadCaches();
};

} // namespace Core
