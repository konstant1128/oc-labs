#pragma once
#include "proto.h"
#include <string>

namespace device {

struct PrinterCfg {
    std::wstring pipe = proto::kPrinterPipe;
    int          speed_kbps = 256;          // фиксированная скорость печати
    std::wstring out_dir = L"out";          // куда «печатать»
    std::string  log_csv = "experiments/printer_log.csv"; // для диаграммы занятости
};
int RunPrinter(const PrinterCfg& cfg);

}