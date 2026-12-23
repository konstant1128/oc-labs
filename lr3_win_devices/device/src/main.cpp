// device - модель периферийного устройства (ЛР N3, шаг 2).
// Режимы:
//   stream  - устройство-источник: именованный канал, выдача данных
//             порциями по 4 КБ с паузами, удерживая заданную скорость;
//   printer - устройство-приёмник для спулера (итерация 4).

#include "stream_server.h"
#include "printer_server.h"
#include "util.h"

#include <windows.h>
#include <mmsystem.h>   // timeBeginPeriod: точные паузы (лекция 5: системный таймер)

#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <string>

namespace {

// Ищет "--name value" в argv начиная с позиции 2; возвращает значение или nullptr.
const wchar_t* OptValue(int argc, wchar_t** argv, const wchar_t* name) {
    for (int i = 2; i + 1 < argc; ++i)
        if (std::wcscmp(argv[i], name) == 0) return argv[i + 1];
    return nullptr;
}

long ParseLong(const wchar_t* v, long fallback) {
    if (!v || !*v) return fallback;
    wchar_t* end = nullptr;
    const long r = std::wcstol(v, &end, 10);
    return (end == v) ? fallback : r;
}

std::uint64_t ParseU64(const wchar_t* v, std::uint64_t fallback) {
    if (!v || !*v) return fallback;
    wchar_t* end = nullptr;
    const unsigned long long r = std::wcstoull(v, &end, 10);
    return (end == v) ? fallback : static_cast<std::uint64_t>(r);
}

int Usage() {
    std::puts(
        "device - модель периферийного устройства (ЛР N3)\n"
        "  device stream  [--pipe <имя>] [--speed <КБ/с>] [--total <байт>] [--sessions <N|0>]\n"
        "  device printer [--pipe <имя>] [--speed <КБ/с>] [--out <каталог>]   (итерация 4)\n"
        "\n"
        "Пример (медленное устройство 64 КБ/с, 1 МиБ на клиента, ждать клиентов постоянно):\n"
        "  device stream --speed 64 --total 1048576\n");
    return 1;
}

} // namespace

int wmain(int argc, wchar_t* argv[]) {
    util::InitConsoleUtf8();
    if (argc < 2) return Usage();

    const std::wstring mode = argv[1];

    if (mode == L"stream") {
        device::StreamCfg cfg;
        if (const wchar_t* v = OptValue(argc, argv, L"--pipe"))      cfg.pipe = v;
        if (const wchar_t* v = OptValue(argc, argv, L"--speed"))     cfg.speed_kbps = static_cast<int>(ParseLong(v, cfg.speed_kbps));
        if (const wchar_t* v = OptValue(argc, argv, L"--total"))     cfg.total = ParseU64(v, cfg.total);
        if (const wchar_t* v = OptValue(argc, argv, L"--sessions"))  cfg.sessions = static_cast<int>(ParseLong(v, cfg.sessions));

        // Повышаем разрешение системного таймера: без этого Sleep(4..15)
        // округляется до кванта ~15.6 мс и скорость 256/1024 КБ/с не выдержать.
        timeBeginPeriod(1);
        const int rc = device::RunStream(cfg);
        timeEndPeriod(1);
        return rc;
    }

    if (mode == L"printer") {
        device::PrinterCfg pcfg;
        if (const wchar_t* v = OptValue(argc, argv, L"--pipe"))  pcfg.pipe = v;
        if (const wchar_t* v = OptValue(argc, argv, L"--speed")) pcfg.speed_kbps = (int)ParseLong(v, pcfg.speed_kbps);
        if (const wchar_t* v = OptValue(argc, argv, L"--out"))   pcfg.out_dir = v;
        return device::RunPrinter(pcfg);
    }

    return Usage();
}