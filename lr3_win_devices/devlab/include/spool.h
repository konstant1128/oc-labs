#pragma once
#include <string>
#include <vector>

namespace spool {
    //клиент: сдать и сразу ввернуться
    int Submit(const std::vector<std::wstring>& files); 
    //клиент6 снимок очереди
    int Status();

    struct SpoolerCfg {
        //устройство-принтер
        std::wstring printer_pipe;
        bool sjf = false;
    };
    //сервер очереди (отдельный процесс)
    int RunSpooler(const SpoolerCfg& cfg);
}