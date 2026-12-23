// Устройство-источник (шаг 2): именованный канал, порции по 4 КБ с паузами.
// Аналог медленного устройства с "регистром готовности": клиент узнаёт о
// данных либо опросом (PeekNamedPipe), либо ожиданием (блокирующее чтение,
// событие) - см. методичку, раздел 3.3.

#include "stream_server.h"
#include "proto.h"
#include "util.h"

#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

namespace device {
namespace {

volatile bool g_stop = false;   // флаг обработчика Ctrl+C

BOOL WINAPI CtrlHandler(DWORD type) {
    switch (type) {
    case CTRL_C_EVENT: case CTRL_BREAK_EVENT:
    case CTRL_CLOSE_EVENT: case CTRL_SHUTDOWN_EVENT:
        g_stop = true;
        return TRUE;
    default:
        return FALSE;
    }
}

struct Clock {                  // точное время через QueryPerformanceCounter
    LARGE_INTEGER freq;
    Clock() { QueryPerformanceFrequency(&freq); }
    double Now() const {
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        return static_cast<double>(t.QuadPart) / static_cast<double>(freq.QuadPart);
    }
};

} // namespace

int RunStream(const StreamCfg& cfg) {
    SetConsoleCtrlHandler(CtrlHandler, TRUE);

    HANDLE hPipe = CreateNamedPipeW(
        cfg.pipe.c_str(),
        PIPE_ACCESS_OUTBOUND,                       // сервер только пишет
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE,
        1,                                          // одна сессия за раз
        proto::kPipeBuffer,                         // буфер ядра 64 КБ (лекция 3.5)
        0, 0, nullptr);
    if (hPipe == INVALID_HANDLE_VALUE) {
        std::printf("[device] CreateNamedPipe: %s\n", util::LastErrorText().c_str());
        return 3;
    }

    std::printf("[device] канал %s готов: %d КБ/с, %s на сессию, сессий: %s. Ctrl+C - выход.\n",
                util::ToUtf8(cfg.pipe).c_str(), cfg.speed_kbps,
                util::FmtBytes(static_cast<double>(cfg.total)).c_str(),
                cfg.sessions == 0 ? "бесконечно" : std::to_string(cfg.sessions).c_str());

    std::vector<char> chunk(proto::kDeviceChunk);
    const double interval =
        static_cast<double>(proto::kDeviceChunk) / (static_cast<double>(cfg.speed_kbps) * 1024.0);
    Clock clock;
    int rc = 0;

    for (long session = 1; cfg.sessions == 0 || session <= cfg.sessions; ++session) {
        if (g_stop) break;

        std::printf("[device] сессия %ld: жду клиента...\n", session);
        if (!ConnectNamedPipe(hPipe, nullptr) && GetLastError() != ERROR_PIPE_CONNECTED) {
            std::printf("[device] ConnectNamedPipe: %s\n", util::LastErrorText().c_str());
            rc = 3;
            break;
        }

        // Выдача: записали порцию - ждём до следующего "тика" графика.
        // Если клиент не читает, WriteFile упрётся в буфер ядра - это
        // естественное давление (backpressure), согласование скоростей буфером.
        const double t0 = clock.Now();
        std::uint64_t sent = 0;
        bool broken = false;

        for (std::uint64_t tick = 0; sent < cfg.total && !g_stop; ++tick) {
            std::uint32_t n = proto::kDeviceChunk;
            if (cfg.total - sent < n) n = static_cast<std::uint32_t>(cfg.total - sent);
            for (std::uint32_t i = 0; i < n; ++i)               // детерминированный рисунок
                chunk[i] = static_cast<char>((sent + i) & 0xFF);

            DWORD written = 0;
            if (!WriteFile(hPipe, chunk.data(), n, &written, nullptr)) {
                if (GetLastError() == ERROR_BROKEN_PIPE || GetLastError() == ERROR_NO_DATA)
                    std::printf("[device] клиент отключился раньше времени.\n");
                else
                    std::printf("[device] WriteFile: %s\n", util::LastErrorText().c_str());
                broken = true;
                break;
            }
            sent += written;

            const double target = t0 + static_cast<double>(tick + 1) * interval;
            const double now = clock.Now();
            if (now < target) Sleep(static_cast<DWORD>((target - now) * 1000.0));
        }

        const double dt = clock.Now() - t0;
        std::printf("[device] сессия %ld: передано %s за %.2f с (факт %.1f КБ/с)%s\n",
                    session, util::FmtBytes(static_cast<double>(sent)).c_str(), dt,
                    dt > 0 ? sent / 1024.0 / dt : 0.0, broken ? " [прервана]" : "");

        DisconnectNamedPipe(hPipe);
        if (g_stop) break;
    }

    CloseHandle(hPipe);
    std::printf("[device] завершено.\n");
    return rc;
}

} // namespace device