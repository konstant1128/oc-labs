#include "cli.h"
#include "dev.h"
#include "util.h"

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
        "  poll <байт> <период_мс>              приём опросом PeekNamedPipe\n"
        "  block <байт>                         приём блокирующим ReadFile\n"
        "  async <байт>                         приём асинхронно (чтение с событием)\n"
        "  copy <src> <dst> sync|async          копирование файла\n"
        "  spool <файл...>                      сдать задания спулеру\n"
        "  spool-status                         состояние очереди\n"
        "  spooler [--printer <pipe>] [--sjf]   сервер очереди (отдельный процесс)\n");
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

} // namespace

int Run(int argc, wchar_t** argv) {
    util::InitConsoleUtf8();
    if (argc < 2) { Usage(); return 1; }

    const std::wstring cmd = argv[1];
    if (cmd == L"help" || cmd == L"-h" || cmd == L"--help") { Usage(); return 0; }
    if (cmd == L"devices") return CmdDevices();
    if (cmd == L"open")    return CmdOpen(argc, argv);

    // Остальное подключается по итерациям:
    //   2 -> io::Receive (poll/block/async),  3 -> io::Copy,  4 -> spool::*
    std::printf("Команда \"%s\" пока не реализована.\n", util::ToUtf8(cmd).c_str());
    return 2;
}

} // namespace cli