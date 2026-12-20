#include "cli.h"
#include "util.h"
#include <cstdio>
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

} 

int Run(int argc, wchar_t** argv) {
    util::InitConsoleUtf8();
    if (argc < 2) { Usage(); return 1; }

    const std::wstring cmd = argv[1];
    if (cmd == L"help" || cmd == L"-h" || cmd == L"--help") { Usage(); return 0; }

    // Диспетчер подключается по итерациям:
    //   1 -> dev::Map / dev::Open      2 -> io::Receive
    //   3 -> io::Copy                  4 -> spool::Submit / Status / RunSpooler
    std::printf("Команда \"%s\" пока не реализована.\n", util::ToUtf8(cmd).c_str());
    return 2;
}

} 