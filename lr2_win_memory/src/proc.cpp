#include "proc.h"
#include <stdexcept>
#include <cstring>

static std::vector<FakeProcess> g_procs;

// Поиск непрерывной последовательности свободных страниц (first fit)
static int find_contiguous(size_t pages) {
    size_t run = 0;
    for (size_t i = 0; i < MEM_SIZE; ++i) {
        if (mem_page_at(i).free) {
            if (++run == pages) return static_cast<int>(i + 1 - pages);
        } else {
            run = 0;
        }
    }
    return -1;
}

FakeProcess* proc_find(const std::string& name) {
    for (auto& p : g_procs)
        if (p.alive && p.name == name) return &p;
    return nullptr;
}

size_t proc_alive_count() {
    size_t n = 0;
    for (const auto& p : g_procs) if (p.alive) ++n;
    return n;
}

const std::vector<FakeProcess>& proc_list() { return g_procs; }

FakeProcess* proc_create(const std::string& name, size_t pages) {
    if (name.empty())
        throw std::runtime_error("пустое имя");
    if (pages == 0 || pages > MAX_PROC_PAGES)
        throw std::runtime_error("размер: 1.." + std::to_string(MAX_PROC_PAGES) + " страниц");
    if (proc_find(name))
        throw std::runtime_error("имя занято: " + name);
    if (proc_alive_count() >= MAX_PROCS)
        throw std::runtime_error("лимит процессов (" + std::to_string(MAX_PROCS) + ")");

    FakeProcess p;
    p.name = name;
    p.size = pages;
    p.alive = true;

    if (mem_get_mode() == Mode::BASE) {
        // Непрерывное размещение
        int start = find_contiguous(pages);
        if (start < 0) {
            FragInfo f = proc_frag_info();
            throw std::runtime_error(
                "нет непрерывного блока: свободно " + std::to_string(f.free_pages) +
                " стр., макс. блок " + std::to_string(f.max_block) +
                ", запрошено " + std::to_string(pages));
        }

        for (size_t k = 0; k < pages; ++k) {
            size_t idx = static_cast<size_t>(start) + k;
            if (!mem_commit(idx, PAGE_READWRITE)) {
                for (size_t t = 0; t < k; ++t) {
                    size_t j = static_cast<size_t>(start) + t;
                    mem_decommit(j);
                    Page& q = mem_page_at(j);
                    q.owner.clear(); q.free = true;
                }
                throw std::runtime_error("MEM_COMMIT не удался");
            }
            Page& pg = mem_page_at(idx);
            pg.owner = name;
            pg.free  = false;
        }
        p.base = start;
    } else {
        // Постраничное размещение (PAGED)
        p.table.reserve(pages);
        for (size_t k = 0; k < pages; ++k) {
            int frame = -1;
            for (size_t i = 0; i < MEM_SIZE; ++i) {
                if (mem_page_at(i).free) {
                    frame = static_cast<int>(i);
                    break;
                }
            }
            if (frame < 0) {
                // Откат: освободить уже выделенные страницы
                for (int idx : p.table) {
                    mem_decommit(static_cast<size_t>(idx));
                    Page& pg = mem_page_at(static_cast<size_t>(idx));
                    pg.owner.clear(); pg.free = true;
                }
                throw std::runtime_error("недостаточно свободных страниц");
            }

            if (!mem_commit(static_cast<size_t>(frame), PAGE_READWRITE)) {
                for (int idx : p.table) {
                    mem_decommit(static_cast<size_t>(idx));
                    Page& pg = mem_page_at(static_cast<size_t>(idx));
                    pg.owner.clear(); pg.free = true;
                }
                throw std::runtime_error("MEM_COMMIT не удался");
            }
            Page& pg = mem_page_at(static_cast<size_t>(frame));
            pg.owner = name;
            pg.free  = false;
            p.table.push_back(frame);
        }
        p.base = -1;
    }

    g_procs.push_back(p);
    return &g_procs.back();
}

bool proc_kill(const std::string& name) {
    FakeProcess* p = proc_find(name);
    if (!p) return false;

    if (mem_get_mode() == Mode::BASE) {
        for (size_t k = 0; k < p->size; ++k) {
            size_t idx = static_cast<size_t>(p->base) + k;
            mem_decommit(idx);
            Page& pg = mem_page_at(idx);
            pg.owner.clear(); pg.free = true;
        }
    } else {
        for (int idx : p->table) {                    // понадобится на шаге 4
            mem_decommit(static_cast<size_t>(idx));
            Page& pg = mem_page_at(static_cast<size_t>(idx));
            pg.owner.clear(); pg.free = true;
        }
    }
    p->alive = false;
    p->table.clear();
    return true;
}

bool proc_resolve(FakeProcess& p, size_t offset, void*& out_ptr) {
    if (!p.alive || offset >= p.size * PAGE_SIZE) return false;   // граница модели — программная проверка

    size_t page_no = offset / PAGE_SIZE;
    size_t in_page = offset % PAGE_SIZE;            // смещение при трансляции не меняется

    int frame = (mem_get_mode() == Mode::BASE)
              ? p.base + static_cast<int>(page_no)
              : p.table.at(page_no);

    if (frame < 0 || static_cast<size_t>(frame) >= MEM_SIZE) return false;
    out_ptr = static_cast<char*>(mem_host_ptr(static_cast<size_t>(frame))) + in_page;
    return true;
}

FragInfo proc_frag_info() {
    size_t free_pages = 0, max_block = 0, run = 0;
    for (size_t i = 0; i < MEM_SIZE; ++i) {
        if (mem_page_at(i).free) {
            ++free_pages;
            if (++run > max_block) max_block = run;
        } else {
            run = 0;
        }
    }
    double F = free_pages ? 1.0 - static_cast<double>(max_block) / free_pages : 0.0;
    return { free_pages, max_block, F };
}

int proc_frame_of_page(const FakeProcess& p, size_t page_no) {
    if (!p.alive || page_no >= p.size) return -1;
    if (mem_get_mode() == Mode::BASE) return p.base + static_cast<int>(page_no);
    if (page_no >= p.table.size()) return -1;
    return p.table[page_no];
}

bool proc_translate(FakeProcess& p, size_t offset, TranslateInfo& out) {
    if (!p.alive || offset >= p.size * PAGE_SIZE) return false;

    out.va_offset = offset;
    out.page_no = offset / PAGE_SIZE;
    size_t in_page = offset % PAGE_SIZE;

    int frame = (mem_get_mode() == Mode::BASE)
              ? p.base + static_cast<int>(out.page_no)
              : (out.page_no < p.table.size() ? p.table[out.page_no] : -1);

    if (frame < 0 || static_cast<size_t>(frame) >= MEM_SIZE) return false;

    out.frame = frame;
    out.host_addr = static_cast<char*>(mem_host_ptr(static_cast<size_t>(frame))) + in_page;

    WorkingSetInfo wsi = mem_query_working_set(out.host_addr);
    out.ws_valid = wsi.valid;
    out.ws_protect = wsi.protect;

    return true;
}

bool proc_move(const std::string& name, size_t new_start) {
    if (mem_get_mode() != Mode::PAGED)
        throw std::runtime_error("move доступен только в режиме PAGED");

    FakeProcess* p = proc_find(name);
    if (!p) throw std::runtime_error("нет процесса " + name);

    size_t pages = p->size;
    if (new_start + pages > MEM_SIZE)
        throw std::runtime_error("недостаточно места в окне для перемещения");

    // Проверить, что целевые рамки свободны
    for (size_t k = 0; k < pages; ++k) {
        size_t target = new_start + k;
        if (!mem_page_at(target).free)
            throw std::runtime_error("целевая рамка " + std::to_string(target) + " занята");
    }

    for (size_t k = 0; k < pages; ++k) {
        int old_frame = p->table[k];
        size_t new_frame = new_start + k;

        // Сохранить исходные права
        DWORD prot = mem_page_at(static_cast<size_t>(old_frame)).protect;

        // Временно разрешить чтение из исходной рамки
        mem_protect(static_cast<size_t>(old_frame), PAGE_READONLY);

        // Закоммитить новую рамку для записи
        if (!mem_commit(new_frame, PAGE_READWRITE)) {
            mem_protect(static_cast<size_t>(old_frame), prot);
            throw std::runtime_error("MEM_COMMIT не удался для рамки " + std::to_string(new_frame));
        }

        // Скопировать данные
        void* src = mem_host_ptr(static_cast<size_t>(old_frame));
        void* dst = mem_host_ptr(new_frame);
        memcpy(dst, src, PAGE_SIZE);

        // Восстановить права на исходной рамке и освободить её
        mem_protect(static_cast<size_t>(old_frame), prot);
        mem_decommit(static_cast<size_t>(old_frame));
        Page& old_page = mem_page_at(static_cast<size_t>(old_frame));
        old_page.owner.clear();
        old_page.free = true;

        // Установить исходные права на новой рамке
        mem_protect(new_frame, prot);
        Page& new_page = mem_page_at(new_frame);
        new_page.owner = name;
        new_page.free = false;

        // Обновить таблицу
        p->table[k] = static_cast<int>(new_frame);
    }
    return true;
}

void proc_defrag() {
    if (mem_get_mode() != Mode::PAGED)
        throw std::runtime_error("defrag доступен только в режиме PAGED");

    struct PageBackup {
        std::string owner;
        size_t page_no;
        std::vector<uint8_t> data;
        DWORD protect;
    };
    std::vector<PageBackup> backups;

    // Фаза 1: собрать данные всех занятых страниц
    for (const auto& p : g_procs) {
        if (!p.alive) continue;
        for (size_t k = 0; k < p.size; ++k) {
            int frame = p.table[k];
            if (frame < 0) continue;

            PageBackup pb;
            pb.owner = p.name;
            pb.page_no = k;
            pb.data.resize(PAGE_SIZE);
            pb.protect = mem_page_at(static_cast<size_t>(frame)).protect;

            // Временно разрешить чтение
            mem_protect(static_cast<size_t>(frame), PAGE_READONLY);
            void* src = mem_host_ptr(static_cast<size_t>(frame));
            memcpy(pb.data.data(), src, PAGE_SIZE);
            mem_protect(static_cast<size_t>(frame), pb.protect);

            backups.push_back(std::move(pb));
        }
    }

    // Фаза 2а: освободить все страницы всех процессов
    for (auto& p : g_procs) {
        if (!p.alive) continue;
        for (int frame : p.table) {
            if (frame < 0) continue;
            mem_decommit(static_cast<size_t>(frame));
            Page& pg = mem_page_at(static_cast<size_t>(frame));
            pg.owner.clear();
            pg.free = true;
        }
        p.table.clear();
    }

    // Фаза 2б: разместить данные заново в начале окна
    size_t next_frame = 0;
    for (auto& pb : backups) {
        FakeProcess* p = proc_find(pb.owner);
        if (!p) continue;

        if (p->table.size() <= pb.page_no)
            p->table.resize(pb.page_no + 1, -1);

        size_t frame = next_frame++;
        if (frame >= MEM_SIZE)
            throw std::runtime_error("окно переполнено при дефрагментации");

        mem_commit(frame, PAGE_READWRITE);
        void* dst = mem_host_ptr(frame);
        memcpy(dst, pb.data.data(), PAGE_SIZE);
        mem_protect(frame, pb.protect);

        Page& pg = mem_page_at(frame);
        pg.owner = pb.owner;
        pg.free = false;

        p->table[pb.page_no] = static_cast<int>(frame);
    }
}