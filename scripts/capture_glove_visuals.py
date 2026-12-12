"""Read-only glove diagnostics for the inspected Windows x64 CS2 client.

No writes, injected code, native game calls, hooks, or configuration changes.
Run with the player alive on a map and the overlay's cosmetic callback idle.
The private layouts below are tied to the exact on-disk client SHA-256.
"""

import argparse
import ctypes as C
from ctypes import wintypes as W
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import struct
import sys


CLIENT_SHA256 = "1891432873ACA046F415471BEC2415410CBA73C44BAA9713DB42C37F05475373"
CLIENT_TIMESTAMP = 1796674819
CLIENT_IMAGE_SIZE = 43606016
# Root RVAs match the user session log; the native table is independently
# referenced by the exact client's handle resolver at RVA 0xC973D1.
PAWN_ROOT = 0x255EAB8
SYSTEM_ROOT = 0x27145B0
NATIVE_TABLE_ROOT = 0x2368860
WORLD_STATE = 0x15F8                 # Constructor RVA 0xC5A84D.
WORLD_OWNER = WORLD_STATE + 0xB0     # Constructor RVA 0xC5A8F4.
HUD_ARMS_HANDLE = 0x1DD8            # Schema record RVA 0x2234140.
VTABLES = {
    0x1D0A7D8: "C_CS2HudModelArms",   # RTTI-derived primary vtable.
    0x1D09E58: "C_CS2HudModelWeapon",
    0x1C88720: "C_WorldModelGloves",
}


class CaptureError(RuntimeError):
    pass


class PROCESSENTRY32W(C.Structure):
    _fields_ = [("dwSize", W.DWORD), ("cntUsage", W.DWORD),
                ("th32ProcessID", W.DWORD), ("th32DefaultHeapID", C.c_size_t),
                ("th32ModuleID", W.DWORD), ("cntThreads", W.DWORD),
                ("th32ParentProcessID", W.DWORD), ("pcPriClassBase", W.LONG),
                ("dwFlags", W.DWORD), ("szExeFile", W.WCHAR * 260)]


class MODULEENTRY32W(C.Structure):
    _fields_ = [("dwSize", W.DWORD), ("th32ModuleID", W.DWORD),
                ("th32ProcessID", W.DWORD), ("GlblcntUsage", W.DWORD),
                ("ProccntUsage", W.DWORD), ("modBaseAddr", C.c_void_p),
                ("modBaseSize", W.DWORD), ("hModule", W.HMODULE),
                ("szModule", W.WCHAR * 256), ("szExePath", W.WCHAR * 260)]


def windows_api():
    if sys.platform != "win32" or C.sizeof(C.c_void_p) != 8:
        raise CaptureError("A 64-bit Python interpreter on Windows is required")
    kernel = C.WinDLL("kernel32", use_last_error=True)
    signatures = {
        "CreateToolhelp32Snapshot": ([W.DWORD, W.DWORD], W.HANDLE),
        "Process32FirstW": ([W.HANDLE, C.POINTER(PROCESSENTRY32W)], W.BOOL),
        "Process32NextW": ([W.HANDLE, C.POINTER(PROCESSENTRY32W)], W.BOOL),
        "Module32FirstW": ([W.HANDLE, C.POINTER(MODULEENTRY32W)], W.BOOL),
        "Module32NextW": ([W.HANDLE, C.POINTER(MODULEENTRY32W)], W.BOOL),
        "CloseHandle": ([W.HANDLE], W.BOOL),
        "OpenProcess": ([W.DWORD, W.BOOL, W.DWORD], W.HANDLE),
        "ReadProcessMemory": ([W.HANDLE, C.c_void_p, C.c_void_p, C.c_size_t,
                               C.POINTER(C.c_size_t)], W.BOOL),
        "GetExitCodeProcess": ([W.HANDLE, C.POINTER(W.DWORD)], W.BOOL),
        "GetProcessTimes": ([W.HANDLE, C.POINTER(W.FILETIME), C.POINTER(W.FILETIME),
                             C.POINTER(W.FILETIME), C.POINTER(W.FILETIME)], W.BOOL),
        "GetCurrentProcessId": ([], W.DWORD),
        "QueryFullProcessImageNameW": ([W.HANDLE, W.DWORD, W.LPWSTR, C.POINTER(W.DWORD)], W.BOOL),
    }
    for name, (args, result) in signatures.items():
        function = getattr(kernel, name)
        function.argtypes, function.restype = args, result
    return kernel


def enumerate_entries(kernel, modules=False, pid=0):
    snapshot = kernel.CreateToolhelp32Snapshot(0x18 if modules else 0x2, pid)
    if snapshot == C.c_void_p(-1).value:
        raise CaptureError(f"Toolhelp snapshot failed: Win32 {C.get_last_error()}")
    kind = MODULEENTRY32W if modules else PROCESSENTRY32W
    first = kernel.Module32FirstW if modules else kernel.Process32FirstW
    next_entry = kernel.Module32NextW if modules else kernel.Process32NextW
    result = []
    try:
        entry = kind()
        entry.dwSize = C.sizeof(entry)
        ok = first(snapshot, C.byref(entry))
        while ok:
            if modules:
                result.append({"name": entry.szModule, "path": entry.szExePath,
                               "base": entry.modBaseAddr, "size": entry.modBaseSize})
            else:
                result.append({"name": entry.szExeFile, "pid": entry.th32ProcessID})
            ok = next_entry(snapshot, C.byref(entry))
        if C.get_last_error() != 18:  # ERROR_NO_MORE_FILES is successful exhaustion.
            raise CaptureError(f"Toolhelp enumeration failed: Win32 {C.get_last_error()}")
        return result
    finally:
        kernel.CloseHandle(snapshot)


class Memory:
    def __init__(self, kernel, pid):
        self.kernel = kernel
        # PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION; no write/operation/thread rights.
        self.handle = kernel.OpenProcess(0x10 | 0x1000, False, pid)
        if not self.handle:
            raise CaptureError(f"Read-only OpenProcess failed: Win32 {C.get_last_error()}")

    def close(self):
        if self.handle:
            self.kernel.CloseHandle(self.handle)
            self.handle = None

    def read(self, address, size):
        if not 0 < size <= 4096 or address < 0x10000 or address + size - 1 > 0x7FFFFFFFFFFF:
            raise CaptureError(f"Invalid read range at 0x{address:X}, size {size}")
        buffer = C.create_string_buffer(size)
        count = C.c_size_t()
        if not self.kernel.ReadProcessMemory(self.handle, address, buffer, size, C.byref(count)):
            raise CaptureError(f"Read failed at 0x{address:X}: Win32 {C.get_last_error()}")
        if count.value != size:
            raise CaptureError(f"Partial read at 0x{address:X}: {count.value}/{size}")
        return buffer.raw

    def value(self, address, fmt="<Q"):
        return struct.unpack(fmt, self.read(address, struct.calcsize(fmt)))[0]

    def string(self, address):
        data = bytearray()
        for n in range(260):
            char = self.read(address + n, 1)[0]
            if not char:
                return data.decode("ascii")
            if char < 32 or char > 126:
                raise CaptureError(f"Non-ASCII model-name byte at index {n}")
            data.append(char)
        raise CaptureError("Model name is not terminated within 260 bytes")

    def process_identity(self):
        code = W.DWORD()
        if not self.kernel.GetExitCodeProcess(self.handle, C.byref(code)) or code.value != 259:
            raise CaptureError("Target process exited or its state is unavailable")
        times = [W.FILETIME() for _ in range(4)]
        if not self.kernel.GetProcessTimes(self.handle, *[C.byref(t) for t in times]):
            raise CaptureError(f"GetProcessTimes failed: Win32 {C.get_last_error()}")
        return times[0].dwLowDateTime | (times[0].dwHighDateTime << 32)

    def process_path(self):
        buffer = C.create_unicode_buffer(32768)
        size = W.DWORD(len(buffer))
        if not self.kernel.QueryFullProcessImageNameW(self.handle, 0, buffer, C.byref(size)):
            raise CaptureError(f"Process image query failed: Win32 {C.get_last_error()}")
        return Path(buffer.value)


def observation(operation):
    try:
        return {"status": "captured", "value": operation()}
    except (CaptureError, UnicodeError) as error:
        return {"status": "unavailable", "error": str(error)}


def resolve_actor(memory, handle_address, chunks, client):
    result = {"handle_address": hex(handle_address)}
    stage = "handle"
    try:
        handle = memory.value(handle_address, "<I")
        result["handle"] = hex(handle)
        if handle in (0xFFFFFFFF, 0xFFFFFFFE):
            return {**result, "status": "missing"}
        stage = "entity_chunk"
        root = chunks + 8 * ((handle & 0x7FFF) >> 9)
        chunk = memory.value(root)
        result["chunk"] = hex(chunk)
        identity = chunk + 0x70 * (handle & 0x1FF)
        stage = "entity_serial"
        serial = memory.value(identity + 0x10, "<I")
        result["stored_handle"] = hex(serial)
        if serial != handle:
            raise CaptureError("Stored entity handle/serial does not match")
        stage = "entity_pointer"
        entity = memory.value(identity)
        result["entity"] = hex(entity)
        vtable = memory.value(entity)
        result["vtable_rva"] = hex(vtable-client)
        result["class"] = VTABLES.get(vtable-client, "unknown vtable")
        result["owner_handle"] = observation(lambda: hex(memory.value(entity+0x520, "<I")))
        result["scene"] = observation(lambda: hex(memory.value(entity+0x330)))

        def model():
            scene = memory.value(entity+0x330)
            name = memory.value(scene+0x140+0xA8)
            text = memory.string(name)
            if memory.value(entity+0x330) != scene or memory.value(scene+0x140+0xA8) != name:
                raise CaptureError("Scene/model binding changed during capture")
            return {"name_field": hex(scene+0x140+0xA8), "name_pointer": hex(name),
                    "name": text}

        result["model"] = observation(model)
        stage = "identity_recheck"
        if (memory.value(handle_address, "<I") != handle or memory.value(root) != chunk or
                memory.value(identity+0x10, "<I") != serial or memory.value(identity) != entity):
            raise CaptureError("Actor identity changed during capture")
        result["status"] = "captured"
    except CaptureError as error:
        # Intermediate values are explicitly invalidated as a coherent actor observation.
        result.update(status="unavailable", failed_stage=stage, error=str(error),
                      intermediate_values_valid=False)
    return result


def capture(kernel, pid, output):
    modules = [m for m in enumerate_entries(kernel, True, pid) if m["name"].lower() == "client.dll"]
    if len(modules) != 1:
        raise CaptureError(f"Expected one client.dll module, found {len(modules)}")
    module = modules[0]
    path = Path(module["path"]).resolve(strict=True)
    if output.resolve().is_relative_to(path.parents[3]):
        raise CaptureError("Output must be outside the game installation")
    sha = hashlib.sha256(path.read_bytes()).hexdigest().upper()
    if sha != CLIENT_SHA256:
        raise CaptureError("Unsupported client.dll SHA-256; private layouts are not revalidated")
    memory = Memory(kernel, pid)
    try:
        created = memory.process_identity()
        if memory.process_path().name.lower() != "cs2.exe":
            raise CaptureError("The opened process handle does not belong to cs2.exe")
        client = module["base"]
        if memory.read(client, 2) != b"MZ":
            raise CaptureError("Mapped client DOS signature changed")
        nt_offset = memory.value(client+0x3C, "<I")
        if nt_offset > 0x100000 or memory.read(client+nt_offset, 4) != b"PE\0\0":
            raise CaptureError("Mapped client PE header is invalid")
        timestamp = memory.value(client+nt_offset+8, "<I")
        image_size = memory.value(client+nt_offset+0x50, "<I")
        if (timestamp, image_size) != (CLIENT_TIMESTAMP, CLIENT_IMAGE_SIZE):
            raise CaptureError("Mapped client identity does not match the inspected profile")
        pawn = memory.value(client+PAWN_ROOT)
        system = memory.value(client+SYSTEM_ROOT)
        native_table = memory.value(client+NATIVE_TABLE_ROOT)
        report = {"format": "cs2overlay.glove-visual-snapshot.v1",
                  "observed_utc": datetime.now(timezone.utc).isoformat(), "pid": pid,
                  "creation_filetime": created, "client_sha256": sha, "read_only": True,
                  "pawn": hex(pawn), "system": hex(system), "native_table": hex(native_table),
                  "health": memory.value(pawn+0x34C, "<i"), "team": memory.value(pawn+0x3E7, "<B"),
                  "world_owner": hex(memory.value(pawn+WORLD_OWNER)),
                  "definition": memory.value(pawn+0x17A0+0x1BA, "<H"),
                  "refresh": memory.value(pawn+0x179D, "<B"), "actors": {}}
        for label, address in (("world_gloves", pawn+WORLD_STATE), ("first_person_arms", pawn+HUD_ARMS_HANDLE)):
            report["actors"][label] = {
                "native_table": resolve_actor(memory, address, native_table, client),
                "sdk_table": resolve_actor(memory, address, system+0x10, client),
            }
        if (memory.process_identity() != created or memory.value(client+PAWN_ROOT) != pawn or
                memory.value(client+SYSTEM_ROOT) != system or memory.value(client+NATIVE_TABLE_ROOT) != native_table):
            raise CaptureError("Process/pawn/entity-table identity changed; capture discarded")
        return report
    finally:
        memory.close()


def self_test(kernel):
    pid = kernel.GetCurrentProcessId()
    modules = enumerate_entries(kernel, True, pid)
    if not any(m["name"].lower() == Path(sys.executable).name.lower() for m in modules):
        raise CaptureError("Self-test module enumeration did not find the Python executable")
    if not any(p["pid"] == pid for p in enumerate_entries(kernel)):
        raise CaptureError("Self-test process enumeration did not find the current process")
    memory = Memory(kernel, pid)
    try:
        value = C.c_uint64(0x123456789ABCDEF0)
        text = C.create_string_buffer(b"synthetic-model.vmdl_c")
        if memory.value(C.addressof(value)) != value.value or memory.string(C.addressof(text)) != text.value.decode():
            raise CaptureError("Self-test ReadProcessMemory round trip failed")
        memory.process_identity()
        if memory.process_path().resolve() != Path(sys.executable).resolve():
            raise CaptureError("Self-test process image binding failed")
        # A synthetic local entity graph exercises the real resolver without CS2.
        handle = C.c_uint32(0x8001)
        table, chunk = C.create_string_buffer(8), C.create_string_buffer(0xE000)
        entity, scene = C.create_string_buffer(0x600), C.create_string_buffer(0x300)
        synthetic_client = 0x100000
        struct.pack_into("<Q", table, 0, C.addressof(chunk))
        struct.pack_into("<Q", chunk, 0x70, C.addressof(entity))
        struct.pack_into("<I", chunk, 0x80, handle.value)
        struct.pack_into("<Q", entity, 0, synthetic_client+0x1D0A7D8)
        struct.pack_into("<Q", entity, 0x330, C.addressof(scene))
        struct.pack_into("<Q", scene, 0x1E8, C.addressof(text))

        def actor():
            return resolve_actor(memory, C.addressof(handle), C.addressof(table), synthetic_client)

        observed = actor()
        if (observed["status"] != "captured" or observed["class"] != "C_CS2HudModelArms" or
                observed["model"]["value"]["name"] != text.value.decode()):
            raise CaptureError("Self-test synthetic actor/model capture failed")
        struct.pack_into("<I", chunk, 0x80, 0x10001)
        observed = actor()
        if observed["status"] != "unavailable" or observed["failed_stage"] != "entity_serial":
            raise CaptureError("Self-test accepted a recycled handle")
        struct.pack_into("<I", chunk, 0x80, handle.value)
        struct.pack_into("<Q", scene, 0x1E8, 0)
        observed = actor()
        if observed["status"] != "captured" or observed["model"]["status"] != "unavailable":
            raise CaptureError("Self-test conflated an actor capture with an unavailable model")
        handle.value = 0xFFFFFFFF
        if actor()["status"] != "missing":
            raise CaptureError("Self-test conflated an absent actor with a failed read")
        print("passed: Win64 Toolhelp, read-only handle, process identity, synthetic actor/model reads, recycled handle, unavailable model and missing actor")
    finally:
        memory.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pid", type=int, help="Required only when multiple cs2.exe instances exist")
    parser.add_argument("--output", type=Path, help="JSON path outside the game installation")
    parser.add_argument("--self-test", action="store_true", help="Test Windows APIs on this Python process only")
    args = parser.parse_args()
    if not args.self_test and args.output is None:
        parser.error("--output is required for a game capture")
    try:
        kernel = windows_api()
        if args.self_test:
            self_test(kernel)
            return 0
        matches = [p for p in enumerate_entries(kernel) if p["name"].lower() == "cs2.exe" and
                   (args.pid is None or p["pid"] == args.pid)]
        if len(matches) != 1:
            raise CaptureError(f"Expected one running cs2.exe instance, found {len(matches)}")
        report = capture(kernel, matches[0]["pid"], args.output)
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report, indent=2)+"\n", encoding="utf-8")
        print(f"Read-only snapshot saved: {args.output.resolve()}")
        return 0
    except (CaptureError, OSError, ValueError, struct.error) as error:
        print(f"Glove capture blocked: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
