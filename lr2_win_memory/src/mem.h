#pragma once
#include <windows.h>
#include <cstddef>
#include <string>

constexpr size_t PAGE_SIZE = 4096;
//256 стр - 1 мб
constexpr size_t MEM_SIZE = 256;

enum class Mode {BASE, PAGED};
enum class PageState {RESERVED, COMMITTED};

struct Page {
    //реальный адрес страницы в регионе
    void* host = nullptr;
    DWORD protect = PAGE_READWRITE;
    PageState state = PageState::RESERVED;
    //имя процесса или ""
    std::string owner;
    bool free = true;
};

//инициализация окна модели
void mem_init();

//освобождение окна
void mem_shutdown();

//доступ к странице по индексу
Page& mem_page_at(size_t idx);

//получить реальный указатель на страницу
void* mem_host_ptr(size_t idx);
void* mem_window_base();
int mem_index_of_host(const void* host); 

bool mem_commit(size_t idx, DWORD protect);
bool mem_decommit(size_t idx);
bool mem_protect(size_t idx, DWORD protect);

struct WorkingSetInfo {
    bool valid = false;
    DWORD protect = 0;
};
WorkingSetInfo mem_query_working_set(void* addr);

//получить/установить режим памяти
Mode mem_get_mode();
void mem_set_mode(Mode m);

//проверка наличия живых процессов для запрета смены режима
bool mem_has_active_processes();
void mem_set_active_process_count(int count);