#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace report {

// Единый результат любого измерения: байты, время, CPU (пользователь + ядро)
struct Report {
    bool          ok = false;
    std::string   label;                  // "poll 10ms", "copy async", ...
    std::uint64_t bytes = 0;
    double        wall_ms = 0.0;
    double        cpu_user_ms = 0.0;
    double        cpu_kernel_ms = 0.0;
    std::string   note;                   // ошибка или комментарий

    double cpu_ms()    const { return cpu_user_ms + cpu_kernel_ms; }
    double cpu_share() const { return wall_ms > 0.0 ? cpu_ms() / wall_ms : 0.0; }
    double kbps()      const { return wall_ms > 0.0 ? bytes / 1024.0 / (wall_ms / 1000.0) : 0.0; }
};

void PrintOne(const Report& r);
void PrintTable(const std::vector<Report>& rows);
bool SaveCsv(const std::string& path, const std::vector<Report>& rows);
bool AppendCsv(const std::string& path, const Report& r); //дописывает строку и заголовок при создании

} // namespace report