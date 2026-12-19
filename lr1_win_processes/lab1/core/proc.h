#pragma once 
#include <string>
#include <cstdint>
#include "win_handle.h"

struct ProcessInfo {
    WinHandle process;
    WinHandle thread;
    DWORD     pid = 0;

    // Явное разрешение перемещения
    ProcessInfo() = default;
    ProcessInfo(ProcessInfo&&) = default;
    ProcessInfo& operator=(ProcessInfo&&) = default;
};

//спавн процесса. возвращает оба хендла + PID
ProcessInfo spawn_process(const std::wstring& cmdline);
//ожидание завершения + получение кода выхода
DWORD wait_and_exit(const WinHandle& hProcess);

//снятие cpu времени (user + kernel) в 100нс ед-цах
struct CpuTimes {
    uint64_t user_100ns = 0; //user время
    uint64_t kernel_100ns = 0; //kernel время
};
CpuTimes get_cpu_times(const WinHandle& hProcess);

enum class PriorityClass {
    Idle, BelowNormal, Normal, AboveNormal, High, Realtime
};

void set_priority(const WinHandle& hProcess, PriorityClass prio);