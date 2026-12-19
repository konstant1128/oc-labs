#include "proc.h"
#include <stdexcept>
#include <system_error>

static void throw_last_error(const char* what) {
    DWORD err = ::GetLastError();
    throw std::system_error(err, std::system_category(), what);
}

static DWORD to_win_priority(PriorityClass p) {
    switch (p) {
        case PriorityClass::Idle: return IDLE_PRIORITY_CLASS;
        case PriorityClass::BelowNormal: return BELOW_NORMAL_PRIORITY_CLASS;
        case PriorityClass::Normal: return NORMAL_PRIORITY_CLASS;
        case PriorityClass::AboveNormal: return ABOVE_NORMAL_PRIORITY_CLASS;
        case PriorityClass::High: return HIGH_PRIORITY_CLASS;
        case PriorityClass::Realtime: return REALTIME_PRIORITY_CLASS;
        default: return NORMAL_PRIORITY_CLASS;
    }
}


ProcessInfo spawn_process(const std::wstring& cmdline) {
    STARTUPINFO si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};

    // CreateProcessW может модифицировать cmdline, поэтому копируем.
    std::wstring mutable_cmd = cmdline;
    
    BOOL ok = ::CreateProcessW(
        nullptr,
        mutable_cmd.data(),
        nullptr, nullptr, 
        FALSE,
        0,
        nullptr, nullptr,
        &si, &pi
    );
    if (!ok) throw_last_error("CreateProcessW");

    ProcessInfo info;
    info.process = WinHandle(pi.hProcess);
    info.thread = WinHandle(pi.hThread);
    info.pid = pi.dwProcessId;
    return info;
}

void set_priority(const WinHandle& hProcess, PriorityClass prio) {
    if (!::SetPriorityClass(hProcess.get(), to_win_priority(prio)))
        throw_last_error("SetPriorityClass");
}

DWORD wait_and_exit(const WinHandle& hProcess) {
    DWORD r = ::WaitForSingleObject(hProcess.get(), INFINITE);
    if (r != WAIT_OBJECT_0) throw_last_error("WaitFoorSingleObject");

    DWORD code = 0;
    if (!::GetExitCodeProcess(hProcess.get(), &code)){
        throw_last_error("GetExitCodeProcess");
    }

    return code;
}

CpuTimes get_cpu_times(const WinHandle& hProcess) {
    FILETIME ct, et, kt, ut;
    if (!::GetProcessTimes(hProcess.get(), &ct, &et, &kt, &ut))
        throw_last_error("GetProcessTimes");

    auto to_u64 = [](const FILETIME& ft) -> uint64_t {
        return (static_cast<uint64_t>(ft.dwHighDateTime) << 32)
             |  static_cast<uint64_t>(ft.dwLowDateTime);
    };
    return CpuTimes{ to_u64(ut), to_u64(kt) };
}

