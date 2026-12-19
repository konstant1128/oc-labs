#include "mem.h"
#include "proc.h"
#include "exc.h"
#include "report.h"
#include <iostream>
#include <sstream>
#include <string>
#include <iomanip>
#include <stdexcept>
#include <psapi.h>

static size_t parse_num(const std::string& s) {
    if (s.empty() || s[0] == '-')
        throw std::runtime_error("ожидалось неотрицательное число: " + s);
    int base = (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) ? 16 : 10;
    size_t pos = 0;
    unsigned long long v = std::stoull(s, &pos, base);
    if (pos != s.size()) throw std::runtime_error("не число: " + s);
    return static_cast<size_t>(v);
}

static void handle_violation(FakeProcess* p) {
    print_violation();
    if (p) {
        proc_kill(p->name);
        std::cout << "процесс " << p->name << " снят (страницы освобождены)\n";
    }
}

static void cmd_create(std::istringstream& iss) {
    std::string name, ps;
    if (!(iss >> name >> ps)) throw std::runtime_error("usage: create <имя> <страниц>");
    FakeProcess* p = proc_create(name, parse_num(ps));
    std::cout << "created " << p->name << ": " << p->size << " стр., base=" << p->base
              << ", VA 0.." << (p->size * PAGE_SIZE - 1) << "\n";
}

static void cmd_kill(std::istringstream& iss) {
    std::string name;
    if (!(iss >> name)) throw std::runtime_error("usage: kill <имя>");
    if (!proc_kill(name)) throw std::runtime_error("нет процесса " + name);
    std::cout << "killed " << name << "\n";
}

static void cmd_write(std::istringstream& iss) {
    std::string name, os, vs;
    if (!(iss >> name >> os >> vs))
        throw std::runtime_error("usage: write <имя> <смещение> <байт>");
    size_t off = parse_num(os), val = parse_num(vs);
    if (val > 255) throw std::runtime_error("байт: 0..255");

    FakeProcess* p = proc_find(name);
    if (!p) throw std::runtime_error("нет процесса " + name);

    void* addr = nullptr;
    if (!proc_resolve(*p, off, addr)) {
        std::cout << "[MODEL] граница: VA=" << off << " вне 0.."
                  << (p->size * PAGE_SIZE - 1) << " — процесс снят\n";
        proc_kill(name);
        return;
    }
    exc_reset();
    bool ok = safe_write8(addr, static_cast<uint8_t>(val));
    if (!ok || g_violation.raised) { handle_violation(p); return; }
    std::cout << "write OK: VA=" << off << " host=" << addr
              << " = 0x" << std::hex << std::uppercase << val << std::dec << "\n";
}

static void cmd_read(std::istringstream& iss) {
    std::string name, os;
    if (!(iss >> name >> os)) throw std::runtime_error("usage: read <имя> <смещение>");
    size_t off = parse_num(os);

    FakeProcess* p = proc_find(name);
    if (!p) throw std::runtime_error("нет процесса " + name);

    void* addr = nullptr;
    if (!proc_resolve(*p, off, addr)) {
        std::cout << "[MODEL] граница: VA=" << off << " вне 0.."
                  << (p->size * PAGE_SIZE - 1) << " — процесс снят\n";
        proc_kill(name);
        return;
    }
    exc_reset();
    uint8_t val = 0;
    bool ok = safe_read8(addr, val);
    if (!ok || g_violation.raised) { handle_violation(p); return; }
    std::cout << "read OK: VA=" << off << " host=" << addr << " = 0x"
              << std::hex << std::uppercase << static_cast<unsigned>(val)
              << std::dec << " (" << static_cast<unsigned>(val) << ")\n";
}


static void cmd_translate(std::istringstream& iss) {
    std::string name, os;
    if (!(iss >> name >> os)) throw std::runtime_error("usage: translate <имя> <смещение>");
    size_t off = parse_num(os);

    FakeProcess* p = proc_find(name);
    if (!p) throw std::runtime_error("нет процесса " + name);

    TranslateInfo ti;
    if (!proc_translate(*p, off, ti)) {
        std::cout << "[MODEL] граница: VA=" << off << " вне 0.."
                  << (p->size * PAGE_SIZE - 1) << "\n";
        return;
    }
    print_translate(ti);
}

static void cmd_move(std::istringstream& iss) {
    std::string name, ns;
    if (!(iss >> name >> ns))
        throw std::runtime_error("usage: move <имя> <новая_страница>");
    size_t new_start = parse_num(ns);
    proc_move(name, new_start);
    std::cout << "move OK: " << name << " перемещён на страницу " << new_start << "\n";
}

static void cmd_defrag(std::istringstream& iss) {
    FragInfo before = proc_frag_info();
    proc_defrag();
    FragInfo after = proc_frag_info();
    std::cout << "defrag OK:\n"
              << "  до:    free=" << before.free_pages
              << " max_block=" << before.max_block
              << " F=" << std::fixed << std::setprecision(3) << before.F << "\n"
              << "  после: free=" << after.free_pages
              << " max_block=" << after.max_block
              << " F=" << std::fixed << std::setprecision(3) << after.F << "\n";
}

static void cmd_exec(std::istringstream& iss) {
    std::string name, os;
    if (!(iss >> name >> os)) throw std::runtime_error("usage: exec <имя> <смещение>");
    size_t off = parse_num(os);

    FakeProcess* p = proc_find(name);
    if (!p) throw std::runtime_error("нет процесса " + name);

    void* addr = nullptr;
    if (!proc_resolve(*p, off, addr)) {
        std::cout << "[MODEL] граница: VA=" << off << " вне 0.."
                  << (p->size * PAGE_SIZE - 1) << " — процесс снят\n";
        proc_kill(name);
        return;
    }
    exc_reset();
    bool ok = safe_exec(addr);
    if (!ok || g_violation.raised) { handle_violation(p); return; }
    std::cout << "exec OK: VA=" << off << " host=" << addr << " (исполнение прошло)\n";
}

static void cmd_protect(std::istringstream& iss) {
    std::string name, ps, rights;
    if (!(iss >> name >> ps >> rights))
        throw std::runtime_error("usage: protect <имя> <страница> <rw|rx|ro|na|guard>");
    FakeProcess* p = proc_find(name);
    if (!p) throw std::runtime_error("нет процесса " + name);
    size_t page_no = parse_num(ps);
    int frame = proc_frame_of_page(*p, page_no);
    if (frame < 0) throw std::runtime_error("страница вне процесса");

    DWORD prot;
    if      (rights == "rw")    prot = PAGE_READWRITE;
    else if (rights == "ro")    prot = PAGE_READONLY;
    else if (rights == "rx")    prot = PAGE_EXECUTE_READ;
    else if (rights == "na")    prot = PAGE_NOACCESS;
    else if (rights == "guard") prot = PAGE_GUARD | PAGE_READWRITE;
    else throw std::runtime_error("неизвестные права: " + rights);

    if (!mem_protect(static_cast<size_t>(frame), prot))
        throw std::runtime_error("VirtualProtect не удался");
    std::cout << "protect OK: " << name << " стр. " << page_no << " -> " << rights << "\n";
}

static void cmd_peek(std::istringstream& iss) {
    std::string ps;
    if (!(iss >> ps)) throw std::runtime_error("usage: peek <индекс_страницы>");
    size_t idx = parse_num(ps);
    if (idx >= MEM_SIZE) throw std::runtime_error("индекс вне окна");
    void* addr = mem_host_ptr(idx);
    exc_reset();
    uint8_t val = 0;
    bool ok = safe_read8(addr, val);
    if (!ok || g_violation.raised) { print_violation(); return; }
    std::cout << "peek OK: стр. " << idx << " addr=" << addr << " = 0x"
              << std::hex << std::uppercase << static_cast<unsigned>(val) << std::dec << "\n";
}

static void cmd_poke(std::istringstream& iss) {
    std::string ps, vs;
    if (!(iss >> ps >> vs)) throw std::runtime_error("usage: poke <индекс_страницы> <байт>");
    size_t idx = parse_num(ps), val = parse_num(vs);
    if (idx >= MEM_SIZE) throw std::runtime_error("индекс вне окна");
    if (val > 255) throw std::runtime_error("байт: 0..255");
    void* addr = mem_host_ptr(idx);
    exc_reset();
    bool ok = safe_write8(addr, static_cast<uint8_t>(val));
    if (!ok || g_violation.raised) { print_violation(); return; }
    std::cout << "poke OK: стр. " << idx << " addr=" << addr << " = 0x"
              << std::hex << std::uppercase << val << std::dec << "\n";
}

static void cmd_mode(std::istringstream& iss) {
    std::string m;
    if (!(iss >> m)) throw std::runtime_error("usage: mode base|paged");
    if (proc_alive_count() > 0)
        throw std::runtime_error("режим меняется только до создания процессов");
    if      (m == "base")  { mem_set_mode(Mode::BASE);  std::cout << "mode = BASE\n"; }
    else if (m == "paged") { mem_set_mode(Mode::PAGED); std::cout << "mode = PAGED\n"; }
    else throw std::runtime_error("неизвестный режим: " + m);
}

static void cmd_ws(std::istringstream& iss) {
    PROCESS_MEMORY_COUNTERS pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        std::cout << "Working Set: " << pmc.WorkingSetSize / 1024 << " KB ("
                  << pmc.WorkingSetSize << " bytes)\n";
    } else {
        std::cout << "GetProcessMemoryInfo не удался\n";
    }
}


static void print_help() {
    std::cout <<
        "  mode base|paged          режим диспетчера (до создания процессов)\n"
        "  create <имя> <страниц>   создать процесс\n"
        "  kill <имя>               снять процесс, освободить страницы\n"
        "  write <имя> <off> <байт> запись по смещению (dec или 0xhex)\n"
        "  read  <имя> <off>        чтение по смещению\n"
        "  translate <имя> <off>  трансляция: вирт. страница, рамка, VA окна, WorkingSet\n"
        "  move <имя> <стр>         переместить процесс (только PAGED)\n"
        "  defrag                   уплотнить память, вывести F до/после (только PAGED)\n"
        "  exec  <имя> <off>        попытка исполнения по смещению (эксперимент)\n"
        "  protect <имя> <стр> <права>  сменить права страницы: rw|rx|ro|na|guard\n"
        "  peek  <индекс>           чтение страницы окна напрямую (эксперименты)\n"
        "  poke  <индекс> <байт>    запись страницы окна напрямую (эксперименты)\n"
        "  maps                     карта окна модели + метрика F\n"
        "  procs                    список процессов и их VA\n"
        "  ws                       показать размер рабочего множества (эксперимент 4)\n"
        "  help | quit\n";
}

int main() {
    SetConsoleOutputCP(CP_UTF8);   
    SetConsoleCP(CP_UTF8); 
    try {
        mem_init();
        exc_install();
    } catch (const std::exception& e) {
        std::cerr << "fatal: " << e.what() << "\n";
        return 1;
    }
    std::cout << "memlab: окно " << MEM_SIZE << " страниц ("
              << MEM_SIZE * PAGE_SIZE / 1024 << " KB), base=" << mem_window_base() << "\n";
    print_help();

    std::string line;
    while (true) {
        std::cout << "> ";
        if (!std::getline(std::cin, line)) break;
        std::istringstream iss(line);
        std::string cmd;
        if (!(iss >> cmd)) continue;

        try {
            if      (cmd == "quit" || cmd == "exit") break;
            else if (cmd == "help")    print_help();
            else if (cmd == "mode")    cmd_mode(iss);
            else if (cmd == "create")  cmd_create(iss);
            else if (cmd == "kill")    cmd_kill(iss);
            else if (cmd == "write")   cmd_write(iss);
            else if (cmd == "read")    cmd_read(iss);
            else if (cmd == "translate") cmd_translate(iss);
            else if (cmd == "move")   cmd_move(iss);
            else if (cmd == "defrag") cmd_defrag(iss);
            else if (cmd == "exec")    cmd_exec(iss);
            else if (cmd == "protect") cmd_protect(iss);
            else if (cmd == "peek")    cmd_peek(iss);
            else if (cmd == "poke")    cmd_poke(iss);
            else if (cmd == "maps")    print_maps();
            else if (cmd == "ws")      cmd_ws(iss);
            else if (cmd == "procs")   print_procs();
            else std::cout << "неизвестная команда: " << cmd << "\n";
        } catch (const std::exception& e) {
            std::cout << "Ошибка: " << e.what() << "\n";
        }
    }

    exc_uninstall();
    mem_shutdown();
    return 0;
}