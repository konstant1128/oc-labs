#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include <windows.h>

struct JobPhase {
    std::wstring type;
    DWORD ms;
};

struct Job {
    std::wstring name;
    std::vector<JobPhase> phases;
};

struct ProcessState {
    std::wstring name;
    bool is_alive = false;
    bool is_finished = false;
    uint64_t cpu_time_100ns = 0;
    uint64_t start_tick = 0;
    uint64_t finish_tick = 0;
    char current_symbol = ' ';
};

std::vector<Job> parse_jobs_file(const std::wstring& path);