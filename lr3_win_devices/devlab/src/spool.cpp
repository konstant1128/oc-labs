// Спулер (шаг 5): очередь заданий, клиент и сервер очереди.
// Спулинг = буферизация целых заданий: клиент сдаёт
// задание и сразу получает управление; задание целиком ложится на диск
// (out\spool), сервер очереди по одному передаёт задания принтеру.
// Потоки - WinAPI (CreateThread + CRITICAL_SECTION + CONDITION_VARIABLE).

#include "spool.h"
#include "proto.h"
#include "util.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <cwchar>
#include <deque>
#include <string>
#include <vector>

namespace spool {
namespace {

volatile bool g_stop = false;
HANDLE g_stopEvent = nullptr;

struct JobMeta {
    long id = 0;
    std::wstring name;
    std::wstring spool_path;
    std::uint64_t size = 0;
    double submit_ms = 0;
    double start_ms = 0;
    bool printing = false;
};

struct Queue {
    CRITICAL_SECTION cs;
    CONDITION_VARIABLE cv;
    std::deque<JobMeta> jobs;
    long next_id = 1;
};
Queue g_q;

BOOL WINAPI CtrlHandler(DWORD type) {
    switch (type) {
    case CTRL_C_EVENT: case CTRL_BREAK_EVENT:
    case CTRL_CLOSE_EVENT: case CTRL_SHUTDOWN_EVENT:
        if (g_stopEvent) SetEvent(g_stopEvent);
        return TRUE;
    default: return FALSE;
    }
}

double NowEpochMs() {
    FILETIME ft; GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER u;
    u.LowPart = ft.dwLowDateTime; u.HighPart = ft.dwHighDateTime;
    return (double)u.QuadPart / 10000.0;
}

bool ReadExact(HANDLE h, void* buf, DWORD want) {
    DWORD got = 0;
    while (got < want) {
        DWORD rd = 0;
        if (!ReadFile(h, (char*)buf + got, want - got, &rd, nullptr) || rd == 0) return false;
        got += rd;
    }
    return true;
}

bool WriteAll(HANDLE h, const void* data, DWORD size) {
    const char* p = (const char*)data;
    DWORD done = 0;
    while (done < size) {
        DWORD wr = 0;
        if (!WriteFile(h, p + done, size - done, &wr, nullptr) || wr == 0) return false;
        done += wr;
    }
    return true;
}

// ---------- сервер: приём заданий ----------

void HandleSubmit(HANDLE h) {
    proto::JobHeader hdr = {};
    if (!ReadExact(h, &hdr, sizeof hdr) || hdr.magic != proto::kJobMagic) {
        WriteAll(h, "ERR header\n", 11);
        return;
    }
    EnterCriticalSection(&g_q.cs);
    const long id = g_q.next_id++;
    LeaveCriticalSection(&g_q.cs);

    const std::wstring name(hdr.name, wcsnlen(hdr.name, 64));
    const std::wstring spool = L"out\\spool\\" + std::to_wstring(id) + L"_" + name;
    HANDLE hf = CreateFileW(spool.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (hf == INVALID_HANDLE_VALUE) { WriteAll(h, "ERR spoolfile\n", 14); return; }

    std::vector<char> buf(65536);
    std::uint64_t got = 0;
    bool ok = true;
    while (got < hdr.size) {
        const DWORD want = (DWORD)std::min<std::uint64_t>(hdr.size - got, buf.size());
        DWORD rd = 0;
        if (!ReadFile(h, buf.data(), want, &rd, nullptr) || rd == 0) { ok = false; break; }
        DWORD wr = 0;
        if (!WriteFile(hf, buf.data(), rd, &wr, nullptr) || wr != rd) { ok = false; break; }
        got += rd;
    }
    CloseHandle(hf);
    if (!ok || got != hdr.size) {
        DeleteFileW(spool.c_str());
        WriteAll(h, "ERR payload\n", 12);
        return;
    }

    EnterCriticalSection(&g_q.cs);
    JobMeta m;
    m.id = id; m.name = name; m.spool_path = spool; m.size = hdr.size;
    m.submit_ms = NowEpochMs(); m.printing = false;
    g_q.jobs.push_back(m);
    WakeConditionVariable(&g_q.cv);
    LeaveCriticalSection(&g_q.cs);

    char ack[32];
    const int n = std::snprintf(ack, sizeof ack, "OK id=%ld\n", id);
    WriteAll(h, ack, (DWORD)n);
    char dummy;
    DWORD rd = 0;
    ReadFile(h, &dummy, 1, &rd, nullptr); 
}

DWORD WINAPI SubmitThread(LPVOID) {
    while (!g_stop) {
        HANDLE h = CreateNamedPipeW(proto::kSpoolPipe, PIPE_ACCESS_INBOUND,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE, 1, proto::kPipeBuffer, 0, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) break;
        if (!ConnectNamedPipe(h, nullptr) && GetLastError() != ERROR_PIPE_CONNECTED) {
            CloseHandle(h); continue;
        }
        HandleSubmit(h);
        DisconnectNamedPipe(h);
        CloseHandle(h);
    }
    return 0;
}

// ---------- сервер: статус очереди ----------

std::string Snapshot() {
    EnterCriticalSection(&g_q.cs);
    std::string s;
    char line[320];
    const double now = NowEpochMs();
    bool busy = false;
    for (const auto& j : g_q.jobs) if (j.printing) busy = true;
    std::snprintf(line, sizeof line, "принтер: %s, в очереди заданий: %zu\n",
                  busy ? "ЗАНЯТ" : "свободен", g_q.jobs.size());
    s += line;
    for (const auto& j : g_q.jobs) {
        if (j.printing)
            std::snprintf(line, sizeof line, "  #%ld %-14s %8llu байт  ПЕЧАТАЕТСЯ %.0f мс\n",
                          j.id, util::ToUtf8(j.name).c_str(), (unsigned long long)j.size,
                          now - j.start_ms);
        else
            std::snprintf(line, sizeof line, "  #%ld %-14s %8llu байт  ждёт %.0f мс\n",
                          j.id, util::ToUtf8(j.name).c_str(), (unsigned long long)j.size,
                          now - j.submit_ms);
        s += line;
    }
    LeaveCriticalSection(&g_q.cs);
    return s;
}

DWORD WINAPI CtlThread(LPVOID) {
    while (!g_stop) {
        HANDLE h = CreateNamedPipeW(proto::kSpoolCtlPipe, PIPE_ACCESS_OUTBOUND,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE, 1, proto::kPipeBuffer, 0, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) break;
        if (!ConnectNamedPipe(h, nullptr) && GetLastError() != ERROR_PIPE_CONNECTED) {
            CloseHandle(h); continue;
        }
        const std::string s = Snapshot();
        WriteAll(h, s.data(), (DWORD)s.size());
        DisconnectNamedPipe(h);
        CloseHandle(h);
    }
    return 0;
}

// ---------- сервер: выдача заданий принтеру ----------

bool SendToPrinter(const SpoolerCfg& cfg, const JobMeta& job) {
    HANDLE hp = INVALID_HANDLE_VALUE;
    while (!g_stop) {
        hp = CreateFileW(cfg.printer_pipe.c_str(), GENERIC_WRITE, 0, nullptr,
                         OPEN_EXISTING, 0, nullptr);
        if (hp != INVALID_HANDLE_VALUE) break;
        Sleep(50);   // принтер ещё не поднялся - ждём
    }
    if (hp == INVALID_HANDLE_VALUE) return false;

    proto::JobHeader hdr = {};
    hdr.magic = proto::kJobMagic;
    hdr.version = 1;
    hdr.size = job.size;
    std::wcsncpy(hdr.name, job.name.c_str(), 63);
    bool ok = WriteAll(hp, &hdr, sizeof hdr);
    if (ok) {
        HANDLE hf = CreateFileW(job.spool_path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                nullptr, OPEN_EXISTING, 0, nullptr);
        if (hf == INVALID_HANDLE_VALUE) ok = false;
        else {
            std::vector<char> buf(65536);
            for (;;) {
                DWORD rd = 0;
                if (!ReadFile(hf, buf.data(), (DWORD)buf.size(), &rd, nullptr)) { ok = false; break; }
                if (rd == 0) break;
                if (!WriteAll(hp, buf.data(), rd)) { ok = false; break; }
            }
            CloseHandle(hf);
        }
    }
    CloseHandle(hp);
    return ok;
}

// Выбор задания: FIFO по умолчанию, SJF - наименьшее среди ожидающих
bool PickLocked(const SpoolerCfg& cfg, JobMeta& out) {
    size_t idx = (size_t)-1;
    for (size_t i = 0; i < g_q.jobs.size(); ++i) {
        if (g_q.jobs[i].printing) continue;
        if (idx == (size_t)-1) { idx = i; if (!cfg.sjf) break; }
        else if (cfg.sjf && g_q.jobs[i].size < g_q.jobs[idx].size) idx = i;
    }
    if (idx == (size_t)-1) return false;
    g_q.jobs[idx].printing = true;
    g_q.jobs[idx].start_ms = NowEpochMs();
    out = g_q.jobs[idx];
    return true;
}

DWORD WINAPI PrinterThread(LPVOID param) {
    const SpoolerCfg& cfg = *(const SpoolerCfg*)param;
    while (!g_stop) {
        JobMeta job;
        EnterCriticalSection(&g_q.cs);
        while (!g_stop && !PickLocked(cfg, job))
            SleepConditionVariableCS(&g_q.cv, &g_q.cs, INFINITE);
        LeaveCriticalSection(&g_q.cs);
        if (g_stop) break;

        const double waited = job.start_ms - job.submit_ms;
        std::printf("[spooler] задание #%ld \"%s\" (%llu байт): ждало %.0f мс -> принтер\n",
                    job.id, util::ToUtf8(job.name).c_str(),
                    (unsigned long long)job.size, waited);
        const bool ok = SendToPrinter(cfg, job);
        std::printf("[spooler] задание #%ld: %s\n", job.id, ok ? "напечатано" : "ОШИБКА печати");

        EnterCriticalSection(&g_q.cs);
        for (auto it = g_q.jobs.begin(); it != g_q.jobs.end(); ++it)
            if (it->id == job.id) { g_q.jobs.erase(it); break; }
        LeaveCriticalSection(&g_q.cs);
        if (ok) DeleteFileW(job.spool_path.c_str());
    }
    return 0;
}

} // namespace

// ---------- клиент ----------

int Submit(const std::vector<std::wstring>& files) {
    int rc = 0;
    for (const auto& path : files) {
        HANDLE hf = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                nullptr, OPEN_EXISTING, 0, nullptr);
        if (hf == INVALID_HANDLE_VALUE) {
            std::printf("spool: %s: %s\n", util::ToUtf8(path).c_str(), util::LastErrorText().c_str());
            rc = 3; continue;
        }
        LARGE_INTEGER sz = {};
        GetFileSizeEx(hf, &sz);
        std::wstring name = path;
        const size_t slash = name.find_last_of(L"\\/");
        if (slash != std::wstring::npos) name.erase(0, slash + 1);

        HANDLE hp = CreateFileW(proto::kSpoolPipe, GENERIC_WRITE, 0, nullptr,
                                OPEN_EXISTING, 0, nullptr);
        if (hp == INVALID_HANDLE_VALUE) {
            std::printf("spool: очередь недоступна (%s) - запустите: devlab spooler\n",
                        util::LastErrorText().c_str());
            CloseHandle(hf);
            return 3;
        }
        proto::JobHeader hdr = {};
        hdr.magic = proto::kJobMagic;
        hdr.version = 1;
        hdr.size = (std::uint64_t)sz.QuadPart;
        std::wcsncpy(hdr.name, name.c_str(), 63);

        bool ok = WriteAll(hp, &hdr, sizeof hdr);
        std::vector<char> buf(65536);
        while (ok) {
            DWORD rd = 0;
            if (!ReadFile(hf, buf.data(), (DWORD)buf.size(), &rd, nullptr)) { ok = false; break; }
            if (rd == 0) break;
            ok = WriteAll(hp, buf.data(), rd);
        }
        CloseHandle(hf);
        char ack[64] = {};
        DWORD rd = 0;
        ReadFile(hp, ack, sizeof ack - 1, &rd, nullptr);
        CloseHandle(hp);
        std::printf("spool: %s (%llu байт) -> %s", util::ToUtf8(name).c_str(),
                    (unsigned long long)hdr.size, ack);
        if (!ok) rc = 3;
    }
    return rc;
}

int Status() {
    HANDLE h = CreateFileW(proto::kSpoolCtlPipe, GENERIC_READ, 0, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        std::puts("spool-status: спулер не запущен (devlab spooler)");
        return 3;
    }
    char buf[4096];
    DWORD rd = 0;
    while (ReadFile(h, buf, sizeof buf - 1, &rd, nullptr) && rd) {
        buf[rd] = 0;
        std::printf("%s", buf);
    }
    CloseHandle(h);
    return 0;
}

// ---------- сервер ----------

int RunSpooler(const SpoolerCfg& cfg) {
    InitializeCriticalSection(&g_q.cs);
    InitializeConditionVariable(&g_q.cv);
    g_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    SetConsoleCtrlHandler(CtrlHandler, TRUE);
    CreateDirectoryW(L"out", nullptr);
    CreateDirectoryW(L"out\\spool", nullptr);

    std::printf("[spooler] очередь запущена: %s, принтер: %s\n",
                cfg.sjf ? "SJF (короткие первыми)" : "FIFO",
                util::ToUtf8(cfg.printer_pipe).c_str());
    std::printf("[spooler] клиенты: devlab spool <файл...>; статус: devlab spool-status\n");

    HANDLE tSubmit = CreateThread(nullptr, 0, SubmitThread, nullptr, 0, nullptr);
    HANDLE tCtl    = CreateThread(nullptr, 0, CtlThread, nullptr, 0, nullptr);
    HANDLE tPrint  = CreateThread(nullptr, 0, PrinterThread, (LPVOID)&cfg, 0, nullptr);

    WaitForSingleObject(g_stopEvent, INFINITE);
    std::printf("\n[spooler] остановка...\n");
    EnterCriticalSection(&g_q.cs);
    g_stop = true;
    WakeAllConditionVariable(&g_q.cv);
    LeaveCriticalSection(&g_q.cs);
    CancelSynchronousIo(tSubmit);   // снять потоки с блокирующих ConnectNamedPipe
    CancelSynchronousIo(tCtl);
    HANDLE th[3] = { tSubmit, tCtl, tPrint };
    WaitForMultipleObjects(3, th, TRUE, 5000);
    CloseHandle(tSubmit); CloseHandle(tCtl); CloseHandle(tPrint);
    CloseHandle(g_stopEvent);
    DeleteCriticalSection(&g_q.cs);
    std::printf("[spooler] завершено.\n");
    return 0;
}

} // namespace spool