#include "report.h"
#include "mem.h"
#include "proc.h"
#include "exc.h" 
#include <iostream>
#include <iomanip>
#include <sstream>

static std::string format_addr(const void* p) {
    std::ostringstream ss;
    ss << "0x" << std::hex << std::uppercase << std::setfill('0')
       << std::setw(12) << reinterpret_cast<uintptr_t>(p);
    return ss.str();
}

static std::string format_protect(DWORD pr) {
    std::string s;
    switch (pr & 0xFF) {
        case PAGE_NOACCESS:          s = "NA";  break;
        case PAGE_READONLY:          s = "RO";  break;
        case PAGE_READWRITE:         s = "RW";  break;
        case PAGE_EXECUTE_READ:      s = "RX";  break;
        case PAGE_EXECUTE_READWRITE: s = "RWX"; break;
        default:                     s = "??";  break;
    }
    if (pr & PAGE_GUARD) s += "|G";
    return s;
}

void print_maps() {
    std::cout << "\n=== MAPS (" << (mem_get_mode() == Mode::BASE ? "BASE" : "PAGED")
              << ", " << MEM_SIZE << " pages / " << MEM_SIZE * PAGE_SIZE / 1024 << " KB) ===\n";
    std::cout << "VA range                              pages  state    prot  use   owner\n";

    size_t i = 0, regions = 0;
    while (i < MEM_SIZE) {
        const Page& first = mem_page_at(i);
        size_t j = i + 1;
        while (j < MEM_SIZE) {                      // склейка смежных страниц с одинаковыми свойствами
            const Page& p = mem_page_at(j);
            if (p.state != first.state || p.protect != first.protect ||
                p.free != first.free   || p.owner   != first.owner) break;
            ++j;
        }
        const void* lo = mem_host_ptr(i);
        const void* hi = static_cast<const char*>(mem_host_ptr(j - 1)) + PAGE_SIZE - 1;

        std::cout << format_addr(lo) << "-" << format_addr(hi)
                  << std::setw(6) << (j - i)
                  << "  " << std::setw(7) << (first.state == PageState::COMMITTED ? "COMMIT" : "RESERVE")
                  << "  " << std::setw(4) << format_protect(first.protect)
                  << "  " << (first.free ? "FREE" : "USED")
                  << "  " << (first.owner.empty() ? "-" : first.owner) << "\n";
        ++regions;
        i = j;
    }

    FragInfo f = proc_frag_info();
    std::cout << "regions=" << regions
              << "  free=" << f.free_pages << " pages"
              << "  max_block=" << f.max_block
              << "  F=" << std::fixed << std::setprecision(3) << f.F << "\n\n";
}

void print_procs() {
    std::cout << "\n=== PROCESSES ===\n"
              << "name        pages  base   process VA range                model window\n";
    size_t n = 0;
    for (const auto& p : proc_list()) {
        if (!p.alive) continue;
        ++n;
        const void* va_hi = reinterpret_cast<const void*>(
            static_cast<uintptr_t>(p.size * PAGE_SIZE - 1));
        std::cout << std::left << std::setw(12) << p.name << std::right
                  << std::setw(5) << p.size
                  << std::setw(6) << p.base << "   "
                  << format_addr(nullptr) << "-" << format_addr(va_hi) << "  "
                  << (p.base >= 0 ? format_addr(mem_host_ptr(static_cast<size_t>(p.base))) : "-")
                  << "\n";
    }
    if (!n) std::cout << "(нет живых процессов)\n";
    std::cout << "\n";
}

void print_violation() {
    const auto& v = g_violation;
    if (!v.raised) {
        std::cout << "(нарушение не зафиксировано)\n";
        return;
    }
    std::cout << "[FAULT] ";
    if (v.code == EXCEPTION_ACCESS_VIOLATION) {
        const char* opstr =
            v.op == 0 ? "чтение" :
            v.op == 1 ? "запись" :
            v.op == 8 ? "исполнение" : "неизвестно";
        std::cout << "ACCESS_VIOLATION op=" << v.op << " (" << opstr << ") addr=" << v.addr;
    } else if (v.code == EXCEPTION_GUARD_PAGE) {
        std::cout << "GUARD_PAGE (первое касание) addr=" << v.addr;
    } else {
        std::cout << "исключение 0x" << std::hex << v.code << std::dec << " addr=" << v.addr;
    }

    int idx = mem_index_of_host(v.addr);
    if (idx >= 0) {
        const Page& pg = mem_page_at(static_cast<size_t>(idx));
        std::cout << " | стр.окна=" << idx
                  << " владелец=" << (pg.owner.empty() ? "-" : pg.owner)
                  << " права=" << format_protect(pg.protect)
                  << " состояние=" << (pg.state == PageState::COMMITTED ? "COMMIT" : "RESERVE");
    } else {
        std::cout << " | адрес вне окна модели";
    }
    std::cout << "\n";
}

void print_translate(const TranslateInfo& ti) {
    std::cout << "Трансляция адреса:\n"
              << "  VA процесса:     смещение " << ti.va_offset << "\n"
              << "  Вирт. страница:  " << ti.page_no << "\n"
              << "  Рамка (индекс):  " << ti.frame << "\n"
              << "  VA окна модели:  " << ti.host_addr << "\n"
              << "  Working Set:     " << (ti.ws_valid ? "Valid=1 (в памяти)" : "Valid=0 (demand-zero)")
              << ", права=" << format_protect(ti.ws_protect) << "\n";
}