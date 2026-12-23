// Устройство-принтер: сервер канала, вычерпывает задания с фиксированной
// скоростью. Кадр задания: JobHeader (proto.h) + payload. Печатает в
// out\<имя>.prn и пишет start/end в CSV - материал для диаграммы занятости.

#include "printer_server.h"
#include "proto.h"
#include "util.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>

namespace device {
namespace {

volatile bool g_stop = false;
BOOL WINAPI CtrlHandler(DWORD type) {
    switch (type) {
    case CTRL_C_EVENT: case CTRL_BREAK_EVENT:
    case CTRL_CLOSE_EVENT: case CTRL_SHUTDOWN_EVENT:
        g_stop = true; return TRUE;
    default: return FALSE;
    }
}

struct Clock {
    LARGE_INTEGER freq;
    Clock() { QueryPerformanceFrequency(&freq); }
    double Now() const {
        LARGE_INTEGER t; QueryPerformanceCounter(&t);
        return (double)t.QuadPart / (double)freq.QuadPart;
    }
};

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

void AppendLog(const std::string& path, const std::string& name,
               std::uint64_t bytes, double start_ms, double end_ms) {
    bool need_header = true;
    if (FILE* p = std::fopen(path.c_str(), "rb")) {
        std::fseek(p, 0, SEEK_END);
        need_header = std::ftell(p) == 0;
        std::fclose(p);
    }
    FILE* f = std::fopen(path.c_str(), "ab");
    if (!f) return;
    if (need_header) std::fprintf(f, "job,bytes,start_epoch_ms,end_epoch_ms\n");
    std::fprintf(f, "%s,%llu,%.1f,%.1f\n", name.c_str(),
                 (unsigned long long)bytes, start_ms, end_ms);
    std::fclose(f);
}

} // namespace

int RunPrinter(const PrinterCfg& cfg) {
    SetConsoleCtrlHandler(CtrlHandler, TRUE);
    CreateDirectoryW(cfg.out_dir.c_str(), nullptr);

    const double interval =
        (double)proto::kDeviceChunk / ((double)cfg.speed_kbps * 1024.0);
    Clock clock;
    std::printf("[printer] канал %s: %d КБ/с, печать в %s\\. Ctrl+C - выход.\n",
                util::ToUtf8(cfg.pipe).c_str(), cfg.speed_kbps,
                util::ToUtf8(cfg.out_dir).c_str());

    for (long session = 1; !g_stop; ++session) {
        HANDLE hPipe = CreateNamedPipeW(cfg.pipe.c_str(), PIPE_ACCESS_INBOUND,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE, 1, proto::kPipeBuffer, 0, 0, nullptr);
        if (hPipe == INVALID_HANDLE_VALUE) {
            std::printf("[printer] CreateNamedPipe: %s\n", util::LastErrorText().c_str());
            return 3;
        }
        if (!ConnectNamedPipe(hPipe, nullptr) && GetLastError() != ERROR_PIPE_CONNECTED) {
            std::printf("[printer] ConnectNamedPipe: %s\n", util::LastErrorText().c_str());
            CloseHandle(hPipe);
            return 3;
        }

        proto::JobHeader hdr = {};
        if (!ReadExact(hPipe, &hdr, sizeof hdr) || hdr.magic != proto::kJobMagic) {
            std::printf("[printer] сессия %ld: плохой заголовок задания, пропуск.\n", session);
            DisconnectNamedPipe(hPipe); CloseHandle(hPipe);
            continue;
        }
        const std::wstring name(hdr.name, wcsnlen(hdr.name, 64));
        const std::wstring out_path = cfg.out_dir + L"\\" + name + L".prn";
        HANDLE hf = CreateFileW(out_path.c_str(), GENERIC_WRITE, 0, nullptr,
                                CREATE_ALWAYS, 0, nullptr);
        if (hf == INVALID_HANDLE_VALUE) {
            std::printf("[printer] %s: %s\n", util::ToUtf8(out_path).c_str(),
                        util::LastErrorText().c_str());
            DisconnectNamedPipe(hPipe); CloseHandle(hPipe);
            continue;
        }

        const double t0 = clock.Now();
        const double e0 = NowEpochMs();
        std::printf("[printer] сессия %ld: печатаю \"%s\" (%llu байт)...\n",
                    session, util::ToUtf8(name).c_str(), (unsigned long long)hdr.size);

        std::vector<char> buf(proto::kDeviceChunk);
        std::uint64_t got = 0, tick = 0;
        bool broken = false;
        while (got < hdr.size) {
            const DWORD want = (DWORD)std::min<std::uint64_t>(hdr.size - got, buf.size());
            DWORD rd = 0;
            if (!ReadFile(hPipe, buf.data(), want, &rd, nullptr) || rd == 0) { broken = true; break; }
            DWORD wr = 0;
            WriteFile(hf, buf.data(), rd, &wr, nullptr);
            got += rd;
            // держим фиксированную скорость выборки: пауза до следующего тика
            const double target = t0 + (double)(tick + 1) * interval;
            const double now = clock.Now();
            if (now < target) Sleep((DWORD)((target - now) * 1000.0));
            ++tick;
        }
        const double dt = clock.Now() - t0;
        CloseHandle(hf);
        std::printf("[printer] \"%s\": %llu байт за %.2f с (%.1f КБ/с)%s\n",
                    util::ToUtf8(name).c_str(), (unsigned long long)got, dt,
                    dt > 0 ? got / 1024.0 / dt : 0.0, broken ? " [обрыв]" : "");
        AppendLog(cfg.log_csv, util::ToUtf8(name), got, e0, NowEpochMs());

        DisconnectNamedPipe(hPipe);
        CloseHandle(hPipe);
    }
    std::printf("[printer] завершено.\n");
    return 0;
}

} // namespace device