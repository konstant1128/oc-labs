// Ядро ввода-вывода (шаги 2-3): три приёма данных от модели устройства.
// Все дескрипторы живут только здесь (правило архитектуры, методичка §5).
//
// Три приёма имеют ЕДИНУЮ сигнатуру:
//   report::Report recv_x(дескриптор канала, const RecvRequest&)
// Диспетчеризация - через таблицу указателей, замер - одним каркасом
// Measure, поэтому сравнение честное: разница только в модели обмена.

#include "io.h"
#include "proto.h"
#include "util.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace io {
namespace {

// ---------- Измерения ----------

struct CpuTimes { double user_ms, kernel_ms; };

// CPU-время процесса (методичка §3.3: до/после цикла - разница и есть цена)
CpuTimes GetCpuTimes() {
    FILETIME creation, exit, kernel, user;
    GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user);
    ULARGE_INTEGER k, u;
    k.LowPart = kernel.dwLowDateTime; k.HighPart = kernel.dwHighDateTime;
    u.LowPart = user.dwLowDateTime;   u.HighPart = user.dwHighDateTime;
    return { (double)u.QuadPart / 10000.0, (double)k.QuadPart / 10000.0 }; // 100 нс -> мс
}

double ClockSeconds() {
    LARGE_INTEGER freq, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart / (double)freq.QuadPart;
}

// Единый каркас замера: любой приём оборачивается одинаково.
template <class Fn>
report::Report Measure(const char* label, Fn fn) {
    const CpuTimes cpu0 = GetCpuTimes();
    const double t0 = ClockSeconds();
    report::Report r = fn();
    const double t1 = ClockSeconds();
    const CpuTimes cpu1 = GetCpuTimes();
    r.label = label;
    r.wall_ms = (t1 - t0) * 1000.0;
    r.cpu_user_ms = cpu1.user_ms - cpu0.user_ms;
    r.cpu_kernel_ms = cpu1.kernel_ms - cpu0.kernel_ms;
    return r;
}

// ---------- Точный сон для цикла опроса ----------
// Ждём на таймере ожидания (объект ядра). При возможности используем
// высокое разрешение (флаг 0x2, Windows 10 1803+), иначе обычный таймер.
// Без этого квант системного таймера ~15.6 мс (лекция 5) склеил бы
// периоды 1/5/10 мс в одну точку на графике цены опроса.
class PreciseSleeper {
    HANDLE hTimer_ = nullptr;
public:
    PreciseSleeper() {
        hTimer_ = CreateWaitableTimerExW(nullptr, nullptr, 0x2 /* HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
        if (!hTimer_)
            hTimer_ = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
    }
    ~PreciseSleeper() { if (hTimer_) CloseHandle(hTimer_); }

    PreciseSleeper(const PreciseSleeper&) = delete;
    PreciseSleeper& operator=(const PreciseSleeper&) = delete;

    void SleepMs(int ms) {
        if (ms <= 0) return;
        if (!hTimer_) { Sleep((DWORD)ms); return; }
        LARGE_INTEGER due;
        due.QuadPart = -(long long)ms * 10000LL;   // относительный срок, шаг 100 нс
        if (!SetWaitableTimer(hTimer_, &due, 0, nullptr, nullptr, FALSE)) {
            Sleep((DWORD)ms);
            return;
        }
        WaitForSingleObject(hTimer_, INFINITE);
    }
};

// ---------- Три приёма с единой сигнатурой ----------

using RecvFn = report::Report(*)(HANDLE, const RecvRequest&);

// 1) Опрос: аналог чтения регистра состояния устройства (методичка §3.3).
//    Между проверками поток спит; цена - частые пробуждения и системные вызовы.
report::Report recv_poll(HANDLE h, const RecvRequest& req) {
    report::Report r;
    PreciseSleeper sleeper;
    std::vector<char> buf(req.chunk);
    std::uint64_t got = 0;

    while (got < req.bytes) {
        DWORD avail = 0;
        if (!PeekNamedPipe(h, nullptr, 0, nullptr, &avail, nullptr)) {
            if (GetLastError() != ERROR_BROKEN_PIPE) r.note = util::LastErrorText();
            break;
        }
        if (avail == 0) {                 // данных нет - ждём и опрашиваем снова
            sleeper.SleepMs(req.poll_period_ms);
            continue;
        }
        const DWORD want = (DWORD)std::min<std::uint64_t>({avail, req.bytes - got, req.chunk});
        DWORD rd = 0;
        if (!ReadFile(h, buf.data(), want, &rd, nullptr) || rd == 0) {
            if (GetLastError() != ERROR_BROKEN_PIPE) r.note = util::LastErrorText();
            break;
        }
        got += rd;
    }
    r.bytes = got;
    r.ok = (got == req.bytes);
    return r;
}

// 2) Блокирующее чтение: поток засыпает в ядре, ядро будит его по готовности
//    данных - аналог ожидания прерывания (методичка §3.3).
report::Report recv_block(HANDLE h, const RecvRequest& req) {
    report::Report r;
    std::vector<char> buf(req.chunk);
    std::uint64_t got = 0;

    while (got < req.bytes) {
        const DWORD want = (DWORD)std::min<std::uint64_t>({req.bytes - got, req.chunk});
        DWORD rd = 0;
        if (!ReadFile(h, buf.data(), want, &rd, nullptr) || rd == 0) {
            if (GetLastError() != ERROR_BROKEN_PIPE) r.note = util::LastErrorText();
            break;
        }
        got += rd;
    }
    r.bytes = got;
    r.ok = (got == req.bytes);
    return r;
}

// 3) Асинхронное чтение: операция запускается и возвращается управление;
//    завершение оповещается событием - аналог прерывания, дошедшего до
//    приложения (методичка §3.3-3.4).
report::Report recv_async(HANDLE h, const RecvRequest& req) {
    report::Report r;
    HANDLE hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr); // manual-reset
    if (!hEvent) { r.note = util::LastErrorText(); return r; }

    std::vector<char> buf(req.chunk);
    std::uint64_t got = 0;

    while (got < req.bytes) {
        OVERLAPPED ov = {};
        ov.hEvent = hEvent;
        ResetEvent(hEvent);

        const DWORD want = (DWORD)std::min<std::uint64_t>({req.bytes - got, req.chunk});
        DWORD rd = 0;
        if (ReadFile(h, buf.data(), want, &rd, &ov)) {
            // данные уже были в буфере ядра - операция завершилась синхронно
            if (rd == 0) break;
            got += rd;
            continue;
        }
        if (GetLastError() != ERROR_IO_PENDING) {
            if (GetLastError() != ERROR_BROKEN_PIPE) r.note = util::LastErrorText();
            break;
        }
        // Операция в полёте: ждём её завершения по событию, а не опросом.
        WaitForSingleObject(hEvent, INFINITE);
        rd = 0;
        if (!GetOverlappedResult(h, &ov, &rd, FALSE)) {
            if (GetLastError() != ERROR_BROKEN_PIPE) r.note = util::LastErrorText();
            break;
        }
        if (rd == 0) break;
        got += rd;
    }

    CloseHandle(hEvent);
    r.bytes = got;
    r.ok = (got == req.bytes);
    return r;
}

} // namespace

// ---------- Публичный интерфейс ----------

report::Report Receive(Mode mode, const RecvRequest& req) {
    // Канал открывается с флагами режима: асинхронный приём требует
    // флаг перекрытия уже в момент открытия. Дескриптор наружу не выходит.
    const DWORD flags = (mode == Mode::Async) ? FILE_FLAG_OVERLAPPED : 0;
    HANDLE h = CreateFileW(req.pipe.c_str(), GENERIC_READ, 0, nullptr,
                           OPEN_EXISTING, flags, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        report::Report r;
        r.note = (GetLastError() == ERROR_FILE_NOT_FOUND)
                     ? "канал не найден - сначала запустите: device.exe stream"
                     : util::LastErrorText();
        return r;
    }

    static const RecvFn table[] = { recv_poll, recv_block, recv_async };
    char label[64];
    switch (mode) {
    case Mode::Poll:  std::snprintf(label, sizeof label, "poll %dms", req.poll_period_ms); break;
    case Mode::Block: std::snprintf(label, sizeof label, "block"); break;
    case Mode::Async: std::snprintf(label, sizeof label, "async"); break;
    }

    const RecvFn fn = table[static_cast<int>(mode)];
    report::Report r = Measure(label, [fn, h, &req]() { return fn(h, req); });

    CloseHandle(h);
    return r;
}

// ---------- Копирование файла (шаг 4) ----------

namespace {

report::Report copy_sync(const CopyRequest& req) {
    report::Report r;
    HANDLE hs = CreateFileW(req.src.c_str(), GENERIC_READ, FILE_SHARE_READ,
                            nullptr, OPEN_EXISTING, 0, nullptr);
    if (hs == INVALID_HANDLE_VALUE) { r.note = "источник: " + util::LastErrorText(); return r; }
    HANDLE hd = CreateFileW(req.dst.c_str(), GENERIC_WRITE, 0,
                            nullptr, CREATE_ALWAYS, 0, nullptr);
    if (hd == INVALID_HANDLE_VALUE) {
        r.note = "приёмник: " + util::LastErrorText();
        CloseHandle(hs);
        return r;
    }

    std::vector<char> buf(req.chunk);
    std::uint64_t total = 0;
    for (;;) {
        DWORD rd = 0;
        if (!ReadFile(hs, buf.data(), (DWORD)buf.size(), &rd, nullptr)) { r.note = util::LastErrorText(); break; }
        if (rd == 0) break;
        DWORD wr = 0;
        if (!WriteFile(hd, buf.data(), rd, &wr, nullptr) || wr != rd) { r.note = util::LastErrorText(); break; }
        total += wr;
    }
    CloseHandle(hs);
    CloseHandle(hd);
    r.bytes = total;
    r.ok = r.note.empty();
    return r;
}

// Асинхронное копирование: до 4 незавершённых чтений одновременно
report::Report copy_async(const CopyRequest& req) {
    report::Report r;
    HANDLE hs = CreateFileW(req.src.c_str(), GENERIC_READ, FILE_SHARE_READ,
                            nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (hs == INVALID_HANDLE_VALUE) { r.note = "источник: " + util::LastErrorText(); return r; }
    HANDLE hd = CreateFileW(req.dst.c_str(), GENERIC_WRITE, 0,
                            nullptr, CREATE_ALWAYS, 0, nullptr);
    if (hd == INVALID_HANDLE_VALUE) {
        r.note = "приёмник: " + util::LastErrorText();
        CloseHandle(hs);
        return r;
    }

    LARGE_INTEGER fsz = {};
    if (!GetFileSizeEx(hs, &fsz)) {
        r.note = util::LastErrorText();
        CloseHandle(hs); CloseHandle(hd);
        return r;
    }
    const std::uint64_t size = (std::uint64_t)fsz.QuadPart;

    struct Slot {
        std::vector<char> buf;
        OVERLAPPED ov = {};
        HANDLE ev = nullptr;
        std::uint64_t offset = 0;
        DWORD bytes = 0;
        bool pending = false, done = false;
    };
    const int K = std::max(1, std::min<int>(req.inflight, 4));
    std::vector<Slot> slots(K);
    for (auto& s : slots) {
        s.buf.resize(req.chunk);
        s.ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    }

    bool failed = false;
    auto issue = [&](Slot& s, std::uint64_t off) {
        const DWORD want = (DWORD)std::min<std::uint64_t>(size - off, req.chunk);
        s.offset = off;
        ZeroMemory(&s.ov, sizeof s.ov);
        s.ov.hEvent = s.ev;
        s.ov.Offset = (DWORD)(off & 0xFFFFFFFFu);
        s.ov.OffsetHigh = (DWORD)(off >> 32);
        ResetEvent(s.ev);
        DWORD rd = 0;
        if (ReadFile(hs, s.buf.data(), want, &rd, &s.ov)) {
            s.bytes = rd; s.done = true; s.pending = false;   // завершилось синхронно (кэш)
            return;
        }
        if (GetLastError() == ERROR_IO_PENDING) { s.pending = true; s.done = false; return; }
        r.note = util::LastErrorText();
        failed = true;
    };

    // Стартовый пакет чтений
    std::uint64_t issued_upto = 0;
    for (auto& s : slots) {
        if (issued_upto >= size) break;
        issue(s, issued_upto);
        if (failed) break;
        issued_upto += req.chunk;
    }

    auto slot_of = [&](std::uint64_t off) -> Slot* {
        for (auto& s : slots)
            if ((s.done || s.pending) && s.offset == off) return &s;
        return nullptr;
    };

    std::uint64_t next_off = 0, written = 0;
    while (written < size && !failed) {
        // 1) Слить готовые куски строго по порядку
        for (;;) {
            Slot* s = slot_of(next_off);
            if (!s || !s->done) break;
            DWORD wr = 0;
            if (!WriteFile(hd, s->buf.data(), s->bytes, &wr, nullptr) || wr != s->bytes) {
                r.note = util::LastErrorText(); failed = true; break;
            }
            written += wr;
            next_off += req.chunk;
            s->done = false;
            if (issued_upto < size) {
                issue(*s, issued_upto);
                issued_upto += req.chunk;
                if (failed) break;
            } else {
                s->pending = false;   // слот свободен
            }
        }
        if (written >= size || failed) break;

        // 2) Ждать ЛЮБОЕ завершившееся чтение (WaitForMultipleObjects),
        //    затем собрать все завершённые
        HANDLE evs[4];
        int n = 0;
        for (auto& s : slots) if (s.pending) evs[n++] = s.ev;
        if (n == 0) { r.note = "внутренняя ошибка: нет активных операций"; failed = true; break; }
        WaitForMultipleObjects(n, evs, FALSE, INFINITE);
        for (auto& s : slots) {
            if (!s.pending) continue;
            if (WaitForSingleObject(s.ev, 0) == WAIT_OBJECT_0) {
                DWORD rd = 0;
                if (!GetOverlappedResult(hs, &s.ov, &rd, FALSE)) {
                    r.note = util::LastErrorText(); failed = true; break;
                }
                s.bytes = rd; s.done = true; s.pending = false;
            }
        }
    }

    for (auto& s : slots) if (s.ev) CloseHandle(s.ev);
    CloseHandle(hs);
    CloseHandle(hd);
    r.bytes = written;
    r.ok = !failed && written == size;
    return r;
}

} // namespace

report::Report Copy(const CopyRequest& req, bool async) {
    if (async) return Measure("copy async", [&]() { return copy_async(req); });
    return Measure("copy sync",  [&]() { return copy_sync(req); });
}

} // namespace io