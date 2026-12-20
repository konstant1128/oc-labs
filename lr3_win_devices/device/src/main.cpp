#include "util.h"
#include <cstdio>

int wmain(int argc, wchar_t* argv[]) {
    util::InitConsoleUtf8();
    std::puts(
        "device - модель периферийного устройства\n"
        "  device stream  [--pipe <имя>] [--speed <КБ/с>] [--total <байт>] [--sessions <N|0>]\n"
        "  device printer [--pipe <имя>] [--speed <КБ/с>] [--out <каталог>]\n");
    if (argc < 2) return 1;
    std::printf("Режим \"%s\" пока не реализован.\n", util::ToUtf8(argv[1]).c_str());
    return 2;
}