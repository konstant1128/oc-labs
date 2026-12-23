#pragma once
#include "proto.h"
#include <string>

namespace device {
    struct StreamCfg {
        std::wstring pipe = proto::kDevicePipe;
        int speed_kbps = 64; //скорость "медленного устройства"
        std::uint64_t total = 1024 * 1024; //объем на одну сессию
        int sessions = 0; //0 - обслуживать до ctrl + c
    };
    int RunStream(const StreamCfg& cfg);
}

