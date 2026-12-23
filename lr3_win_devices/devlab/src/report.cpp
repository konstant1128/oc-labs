#include "report.h"
#include "util.h"
#include <cstdio>

namespace report {

void PrintOne(const Report& r) {
    std::printf("[%s]\n", r.label.c_str());
    std::printf("  принято:    %llu байт (%s)%s\n",
                (unsigned long long)r.bytes, util::FmtBytes((double)r.bytes).c_str(),
                r.ok ? "" : "  [НЕ ПОЛНЫЙ ОБЪЁМ]");
    std::printf("  время:      %.1f мс (%.2f с)\n", r.wall_ms, r.wall_ms / 1000.0);
    std::printf("  CPU:        user %.1f + kernel %.1f = %.1f мс (доля %.2f%%)\n",
                r.cpu_user_ms, r.cpu_kernel_ms, r.cpu_ms(), r.cpu_share() * 100.0);
    std::printf("  скорость:   %.1f КБ/с\n", r.kbps());
    if (!r.note.empty())
        std::printf("  примечание: %s\n", r.note.c_str());
}

void PrintTable(const std::vector<Report>& rows) {
    std::printf("%-14s %12s %12s %10s %10s %10s %8s %10s\n",
                "РЕЖИМ", "БАЙТ", "ВРЕМЯ,МС", "CPU USER", "CPU KERNEL", "CPU ВСЕГО", "ДОЛЯ,%", "КБ/С");
    for (const auto& r : rows) {
        std::printf("%-14s %12llu %12.1f %10.1f %10.1f %10.1f %8.2f %10.1f\n",
                    r.label.c_str(), (unsigned long long)r.bytes, r.wall_ms,
                    r.cpu_user_ms, r.cpu_kernel_ms, r.cpu_ms(),
                    r.cpu_share() * 100.0, r.kbps());
    }
}

bool AppendCsv(const std::string& path, const Report& r) {
    bool need_header = true;
    if (FILE* probe = std::fopen(path.c_str(), "rb")) {
        std::fseek(probe, 0, SEEK_END);
        need_header = std::ftell(probe) == 0;
        std::fclose(probe);
    }
    FILE* f = std::fopen(path.c_str(), "ab");
    if (!f) return false;
    if (need_header) {
        std::fprintf(f, "label,bytes,wall_ms,cpu_user_ms,cpu_kernel_ms,cpu_total_ms,cpu_share_pct,throughput_kbps\n");
    }
    std::fprintf(f, "%s,%llu,%.2f,%.2f,%.2f,%.2f,%.4f,%.2f\n",
                r.label.c_str(), (unsigned long long)r.bytes, r.wall_ms,
                r.cpu_user_ms, r.cpu_kernel_ms, r.cpu_ms(),
                r.cpu_share() * 100.0, r.kbps());
    std::fclose(f);
    return true;
}

}// namespace report