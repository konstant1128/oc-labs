#pragma once
#include <cstdint>

namespace proto {

// Имена каналов: правим только здесь, оба проекта берут отсюда
inline constexpr wchar_t kDevicePipe[]   = L"\\\\.\\pipe\\devlab_device";
inline constexpr wchar_t kPrinterPipe[]  = L"\\\\.\\pipe\\printer";
inline constexpr wchar_t kSpoolPipe[]    = L"\\\\.\\pipe\\devlab_spool";
inline constexpr wchar_t kSpoolCtlPipe[] = L"\\\\.\\pipe\\devlab_spool_ctl";

inline constexpr std::uint32_t kDeviceChunk = 4096;        // методичка: порция 4 КБ
inline constexpr std::uint32_t kPipeBuffer  = 64 * 1024;   // буфер канала (ядро)
inline constexpr std::uint32_t kCopyChunk   = 1024 * 1024; // шаг 4: куски по 1 МБ
inline constexpr int           kMaxInflight = 4;           // шаг 4: до 4 операций

// Заголовок задания на печать: фиксированная POD-структура, идёт по каналу первым
struct JobHeader {
    std::uint32_t magic;      // 'DEVJ'
    std::uint32_t version;    // 1
    std::uint64_t size;       // байт полезной нагрузки
    wchar_t       name[64];   // имя задания
};
inline constexpr std::uint32_t kJobMagic = 0x4A564544; // "DEVJ" LE

} // namespace proto