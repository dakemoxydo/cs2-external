#pragma once

#include <string>
#include <windows.h>

namespace Genesis {

enum class OverlayPhase : LONG {
    Starting,
    WaitingForWindow,
    PreparingGraphics,
    Ready,
    RecoveringGraphics,
    GraphicsError,
    GraphicsFailed,
    RuntimeFailed,
};

// Each launcher session has its own mapping, keyed by its existing stop-event token.
// The child publishes a single value without writing to the log or blocking.
class OverlayPhaseChannel {
public:
    OverlayPhaseChannel() = default;
    ~OverlayPhaseChannel() { Reset(); }
    OverlayPhaseChannel(const OverlayPhaseChannel &) = delete;
    OverlayPhaseChannel &operator=(const OverlayPhaseChannel &) = delete;

    DWORD Create(const std::wstring &stopEvent) {
        Reset();
        const auto name = stopEvent + L".Status";
        const HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE,
                                                   0, sizeof(LONG), name.c_str());
        if (!mapping) return GetLastError();
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            CloseHandle(mapping);
            return ERROR_ALREADY_EXISTS;
        }
        return Bind(mapping);
    }

    DWORD Open(const std::wstring &stopEvent) {
        Reset();
        const auto name = stopEvent + L".Status";
        const HANDLE mapping = OpenFileMappingW(FILE_MAP_WRITE, FALSE, name.c_str());
        return mapping ? Bind(mapping) : GetLastError();
    }

    void Publish(OverlayPhase phase) const {
        if (value_) InterlockedExchange(value_, static_cast<LONG>(phase));
    }

    OverlayPhase Read() const {
        if (!value_) return OverlayPhase::Starting;
        const LONG value = InterlockedCompareExchange(value_, 0, 0);
        if (value < 0 || value > static_cast<LONG>(OverlayPhase::RuntimeFailed)) {
            return OverlayPhase::Starting;
        }
        return static_cast<OverlayPhase>(value);
    }

    void Reset() {
        if (!value_) return;
        UnmapViewOfFile(const_cast<const LONG *>(value_));
        CloseHandle(mapping_);
        value_ = nullptr;
        mapping_ = nullptr;
    }

private:
    DWORD Bind(HANDLE mapping) {
        value_ = static_cast<volatile LONG *>(MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, sizeof(LONG)));
        if (!value_) {
            const DWORD error = GetLastError();
            CloseHandle(mapping);
            return error;
        }
        mapping_ = mapping;
        return ERROR_SUCCESS;
    }

    HANDLE mapping_ = nullptr;
    volatile LONG *value_ = nullptr;
};

} // namespace Genesis
