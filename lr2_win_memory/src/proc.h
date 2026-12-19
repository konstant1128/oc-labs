#pragma once 
#include "mem.h"
#include <string> 
#include <vector>
#include <cstdint>

constexpr size_t MAX_PROCS = 16;
constexpr size_t MAX_PROC_PAGES = 128;

struct FakeProcess {
    std::string name; //PAGED: table[i] - индекс рамки
    std::vector<int> table; //BASE: индекс первой страницы окна 
    int base = -1;  //страниц
    size_t size = 0;
    bool alive = true;
}; 

FakeProcess* proc_create(const std::string& name, size_t pages);
bool proc_kill(const std::string& name);
FakeProcess* proc_find(const std::string& name);
size_t proc_alive_count();
const std::vector<FakeProcess>& proc_list();

bool proc_resolve(FakeProcess& p, size_t offset, void*& out_ptr);

struct FragInfo {
    size_t free_pages; 
    size_t max_block; 
    double F;
};

FragInfo proc_frag_info(); 

int proc_frame_of_page(const FakeProcess& p, size_t page_no);

struct TranslateInfo {
    size_t va_offset; //смещение внутри процесса
    size_t page_no; //номер виртуальной страницы процесса
    int frame; //индекс рамки в окне модели
    void* host_addr; //реальный адрес в окне
    bool ws_valid; //страница в рабочем множестве
    DWORD ws_protect; //права из QueryWorkingSetEx
};

bool proc_translate(FakeProcess& p, size_t offset, TranslateInfo& out);
bool proc_move(const std::string& name, size_t new_start);
void proc_defrag();