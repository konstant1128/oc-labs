#include "mem.h"
#include <stdexcept>
#include <psapi.h>

static void* g_base = nullptr;
static Page  g_pages[MEM_SIZE];
static Mode  g_mode = Mode::BASE;

void mem_init() {
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    if (si.dwPageSize != PAGE_SIZE)
        throw std::runtime_error("размер страницы системы != 4096");

    // Одно резервирование на всё окно; физических рамок пока нет
    g_base = VirtualAlloc(nullptr, MEM_SIZE * PAGE_SIZE, MEM_RESERVE, PAGE_NOACCESS);
    if (!g_base) throw std::runtime_error("VirtualAlloc(MEM_RESERVE) failed");

    for (size_t i = 0; i < MEM_SIZE; ++i) {
        g_pages[i].host    = static_cast<char*>(g_base) + i * PAGE_SIZE;
        g_pages[i].protect = PAGE_NOACCESS;
        g_pages[i].state   = PageState::RESERVED;
        g_pages[i].owner.clear();
        g_pages[i].free    = true;
    }
}

void mem_shutdown() {
    if (g_base) { VirtualFree(g_base, 0, MEM_RELEASE); g_base = nullptr; }
}

Page& mem_page_at(size_t idx) {
    if (idx >= MEM_SIZE) throw std::out_of_range("page index");
    return g_pages[idx];
}

void* mem_host_ptr(size_t idx) { return mem_page_at(idx).host; }
void* mem_window_base()        { return g_base; }

int mem_index_of_host(const void* host) {
    if (!g_base || !host) return -1;
    ptrdiff_t off = static_cast<const char*>(host) - static_cast<const char*>(g_base);
    if (off < 0 || off >= static_cast<ptrdiff_t>(MEM_SIZE * PAGE_SIZE)) return -1;
    return static_cast<int>(off / PAGE_SIZE);
}

bool mem_commit(size_t idx, DWORD protect) {
    Page& p = mem_page_at(idx);
    if (p.state == PageState::COMMITTED) return mem_protect(idx, protect);
    if (!VirtualAlloc(p.host, PAGE_SIZE, MEM_COMMIT, protect)) return false;
    p.state   = PageState::COMMITTED;
    p.protect = protect;
    return true;
}

bool mem_decommit(size_t idx) {
    Page& p = mem_page_at(idx);
    if (p.state == PageState::RESERVED) return true;
    if (!VirtualFree(p.host, PAGE_SIZE, MEM_DECOMMIT)) return false;
    p.state   = PageState::RESERVED;   // резерв окна сохраняется, рамки возвращены ОС
    p.protect = PAGE_NOACCESS;
    return true;
}

bool mem_protect(size_t idx, DWORD protect) {
    Page& p = mem_page_at(idx);
    if (p.state != PageState::COMMITTED) return false;   // VirtualProtect требует commit
    DWORD old = 0;
    if (!VirtualProtect(p.host, PAGE_SIZE, protect, &old)) return false;
    p.protect = protect;
    return true;
}


WorkingSetInfo mem_query_working_set(void* addr) {
    PSAPI_WORKING_SET_EX_INFORMATION info{};
    info.VirtualAddress = addr;
    
    if (!QueryWorkingSetEx(GetCurrentProcess(), &info, sizeof(info))) {
        return {false, 0};
    }
    
    WorkingSetInfo wsi;
    wsi.valid = (info.VirtualAttributes.Flags & 1) != 0;  // бит Valid
    if (wsi.valid) {
        // Извлечь Win32Protection (биты 4-14)
        ULONG_PTR prot_bits = (info.VirtualAttributes.Flags >> 4) & 0x7FF;
        wsi.protect = static_cast<DWORD>(prot_bits);
    }
    return wsi;
}

Mode mem_get_mode()        { return g_mode; }
void mem_set_mode(Mode m)  { g_mode = m; }