#include "cli.h"
#include "dev.h"
#include "io.h"
#include "report.h"
#include "util.h"
#include "proto.h"
#include "spool.h"
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <string>

namespace cli {
namespace {

void Usage() {
    std::puts(
        "devlab - ЛР N3: периферийные устройства в Windows\n"
        "Использование: devlab <команда> [аргументы]\n\n"
        "  devices                              карта устройств (тома, COM*, LPT*, PhysicalDrive*)\n"
        "  open <путь> [--overlapped]           открыть объект, показать тип\n"
        "  poll <байт> <период_мс>              приём опросом (аналог чтения регистра)\n"
        "  block <байт>                         приём блокирующим чтением (ожидание готовности)\n"
        "  async <байт>                         приём асинхронно (чтение с событием)\n"
        "  copy <src> <dst> sync|async          копирование файла (итерация 3)\n"
        "  spool <файл...>                      сдать задания спулеру (итерация 4)\n"
        "  spool-status                         состояние очереди (итерация 4)\n"
        "  spooler [--printer <pipe>] [--sjf]   сервер очереди (итерация 4)\n");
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

int CmdDevices() {
    const auto entries = dev::Map();
    std::printf("Карта устройств (%zu записей):\n", entries.size());
    std::printf("  %-14s %-16s %s\n", "ИМЯ", "ТИП", "ЦЕЛЬ (объект ядра)");
    for (const auto& e : entries)
        std::printf("  %-14s %-16s %s\n",
                    util::ToUtf8(e.name).c_str(), e.kind.c_str(),
                    util::ToUtf8(e.target).c_str());
    return 0;
}

int CmdOpen(int argc, wchar_t** argv) {
    if (argc < 3) {
        std::puts("open: укажите путь. Примеры: open \\\\.\\C: | open COM1 | open data\\big.bin");
        return 1;
    }
    bool overlapped = false;
    for (int i = 3; i < argc; ++i)
        if (std::wcscmp(argv[i], L"--overlapped") == 0) overlapped = true;

    const auto r = dev::Open(argv[2], overlapped);
    std::printf("путь:        %s\n", util::ToUtf8(r.resolved).c_str());
    std::printf("режим:       %s\n", overlapped ? "асинхронный (флаг перекрытия)" : "синхронный");
    if (!r.ok) {
        std::printf("ошибка:      %s\n", r.error.c_str());
        return 3;
    }
    std::printf("доступ:      %s\n", r.access.c_str());
    std::printf("тип объекта: %lu = %s\n", r.file_type, r.type_name.c_str());
    return 0;
}

// Общий вход для команд poll / block / async
int CmdRecv(io::Mode mode, int argc, wchar_t** argv) {
    io::RecvRequest req;   // по умолчанию: 1 МиБ, канал устройства, период 10 мс
    if (argc >= 3) req.bytes = ParseU64(argv[2], req.bytes);
    if (mode == io::Mode::Poll && argc >= 4)
        req.poll_period_ms = static_cast<int>(ParseLong(argv[3], req.poll_period_ms));
    if (req.bytes == 0) { std::puts("Приём: число байт должно быть больше 0."); return 1; }

    std::printf("Приём %llu байт от %s ...\n",
                (unsigned long long)req.bytes, util::ToUtf8(req.pipe).c_str());

    const auto rep = io::Receive(mode, req);
    report::PrintOne(rep);
    if (rep.ok) {
        if (report::AppendCsv("experiments/receive.csv", rep))
            std::printf("  строка добавлена в experiments/receive.csv\n");
        else
            std::printf("  (не удалось открыть experiments/receive.csv - запускайте из корня проекта)\n");
    }
    return rep.ok ? 0 : 3;
}

int CmdCopy(int argc, wchar_t** argv) {
    if (argc < 5) {
        std::puts("copy: использование: copy <источник> <приёмник> sync|async");
        return 1;
    }
    const std::wstring mode = argv[4];
    if (mode != L"sync" && mode != L"async") {
        std::puts("copy: режим должен быть sync или async");
        return 1;
    }
    io::CopyRequest req;
    req.src = argv[2];
    req.dst = argv[3];

    const auto rep = io::Copy(req, mode == L"async");
    report::PrintOne(rep);
    if (rep.ok && report::AppendCsv("experiments/copy.csv", rep))
        std::printf("  строка добавлена в experiments/copy.csv\n");
    return rep.ok ? 0 : 3;
}

} // namespace

int CmdSpool(int argc, wchar_t** argv) {
    if (argc < 3) { std::puts("spool: использование: spool <файл> [файл...]"); return 1; }
    std::vector<std::wstring> files;
    for (int i = 2; i < argc; ++i) files.push_back(argv[i]);
    return spool::Submit(files);
}

int CmdSpooler(int argc, wchar_t** argv) {
    spool::SpoolerCfg cfg;
    cfg.printer_pipe = proto::kPrinterPipe;
    for (int i = 2; i < argc; ++i) {
        if (std::wcscmp(argv[i], L"--sjf") == 0) cfg.sjf = true;
        else if (std::wcscmp(argv[i], L"--printer") == 0 && i + 1 < argc) cfg.printer_pipe = argv[++i];
    }
    return spool::RunSpooler(cfg);
}


int Run(int argc, wchar_t** argv) {
    util::InitConsoleUtf8();
    if (argc < 2) { Usage(); return 1; }

    const std::wstring cmd = argv[1];
    if (cmd == L"help" || cmd == L"-h" || cmd == L"--help") { Usage(); return 0; }
    if (cmd == L"devices") return CmdDevices();
    if (cmd == L"open")    return CmdOpen(argc, argv);
    if (cmd == L"poll")    return CmdRecv(io::Mode::Poll, argc, argv);
    if (cmd == L"block")   return CmdRecv(io::Mode::Block, argc, argv);
    if (cmd == L"async")   return CmdRecv(io::Mode::Async, argc, argv);
    if (cmd == L"copy")    return CmdCopy(argc, argv);
    if (cmd == L"spool")        return CmdSpool(argc, argv);
    if (cmd == L"spool-status") return spool::Status();
    if (cmd == L"spooler")      return CmdSpooler(argc, argv);

    // Итерация 3 -> io::Copy;  итерация 4 -> spool::*
    std::printf("Команда \"%s\" пока не реализована.\n", util::ToUtf8(cmd).c_str());
    return 2;
}

} // namespace cli