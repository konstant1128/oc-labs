#include <windows.h>
#include <iostream>
#include <string>
#include <vector>
#include <algorithm>
#include <iomanip>
#include <cstdlib>
#include <chrono>
#include <thread>

#include "core/proc.h"
#include "core/timer.h"   
#include "core/pipe.h"    
#include "core/gantt.h"

static std::wstring join_args(int argc, wchar_t** argv, int from) {
    std::wstring s;
    for (int i = from; i < argc; ++i) {
        if (i > from) s += L' ';
        std::wstring a = argv[i];
        if (a.find(L' ') != std::wstring::npos) {
            s += L'"' + a + L'"';
        } else {
            s += a;
        }
    }
    return s;
}

static int cmd_run(int argc, wchar_t** argv) {
    if (argc < 3) {
        std::wcerr << L"usage: lab1 run <cmdline...>\n";
        return 1;
    }
    std::wstring cmdline = join_args(argc, argv, 2);

    auto pi = spawn_process(cmdline);
    std::wcout << L"[lab1] spawned PID=" << pi.pid << L"\n";

    // Хендл потока нам не нужен — закрываем сразу.
    pi.thread = WinHandle{};

    DWORD code = wait_and_exit(pi.process);
    std::wcout << L"[lab1] exit code = " << code << L"\n";
    return 0;
}

static int cmd_spawn(int argc, wchar_t** argv) {
    if (argc < 3) {
        std::wcerr << L"usage: lab1 spawn <N>\n";
        return 1;
    }
    int n = static_cast<int>(std::wcstol(argv[2], nullptr, 10));
    if (n <= 0) { std::wcerr << L"N must be > 0\n"; return 1; }
    
    std::vector<double> times_ms;
    times_ms.reserve(n);
    
    for (int i = 0; i < n; ++i) {
        auto t0 = HiResTimer::now();
        auto pi = spawn_process(L".\\worker.exe cpu 0");
        wait_and_exit(pi.process);
        auto t1 = HiResTimer::now();
        times_ms.push_back(HiResTimer::to_seconds(t1 - t0) * 1000.0);
    }
    
    // Статистика
    std::sort(times_ms.begin(), times_ms.end());
    double sum = 0; 
    for (auto t : times_ms) sum += t;
    double avg = sum / n;
    double median = times_ms[n / 2];
    double min_v = times_ms.front();
    double max_v = times_ms.back();
    
    std::wcout << std::fixed << std::setprecision(3);
    std::wcout << L"[spawn] N=" << n 
               << L" avg=" << avg << L"ms"
               << L" median=" << median << L"ms"
               << L" min=" << min_v << L"ms"
               << L" max=" << max_v << L"ms\n";
    auto t0 = HiResTimer::now();
    auto pi = spawn_process(L".\\worker.exe cpu 0");
    wait_and_exit(pi.process);
    auto t1 = HiResTimer::now();
    double dt = HiResTimer::to_seconds(t1 - t0);
    std::wcout << L"[DEBUG] tick diff=" << (t1-t0) << L" seconds=" << dt << L"\n";
    return 0;
}

static int cmd_prio(int argc, wchar_t** argv) {
    (void)argc; (void)argv;
    
    // Запускаем 5 процессов: 1 NORMAL и 4 HIGH
    auto p_low = spawn_process(L".\\worker.exe cpu 5000");
    std::vector<ProcessInfo> highs;
    for (int i = 0; i < 4; ++i) {
        highs.push_back(spawn_process(L".\\worker.exe cpu 5000"));
        set_priority(highs.back().process, PriorityClass::High);
    }
    
    std::wcout << L"[prio] Started 1xNORMAL and 4xHIGH\n";
    
    uint64_t prev_low = 0;
    uint64_t total_low = 0;
    std::vector<uint64_t> prev_h(highs.size(), 0);
    std::vector<uint64_t> total_h(highs.size(), 0);
    
    while (true) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        
        auto t_low = get_cpu_times(p_low.process);
        uint64_t cur_low = t_low.user_100ns + t_low.kernel_100ns;
        total_low += (cur_low - prev_low);
        prev_low = cur_low;
        
        bool all_done = (WaitForSingleObject(p_low.process.get(), 0) == WAIT_OBJECT_0);
        
        for (size_t i = 0; i < highs.size(); ++i) {
            auto t_h = get_cpu_times(highs[i].process);
            uint64_t cur_h = t_h.user_100ns + t_h.kernel_100ns;
            total_h[i] += (cur_h - prev_h[i]);
            prev_h[i] = cur_h;
            
            if (WaitForSingleObject(highs[i].process.get(), 0) != WAIT_OBJECT_0) {
                all_done = false;
            }
        }
        
        if (all_done) break;
    }
    
    wait_and_exit(p_low.process);
    for (auto& h : highs) wait_and_exit(h.process);
    
    double total_sum = total_low;
    for (auto t : total_h) total_sum += t;
    
    std::wcout << std::fixed << std::setprecision(1);
    std::wcout << L"[prio] P_LOW (NORMAL): " << (total_low / total_sum * 100) << L"%\n";
    for (size_t i = 0; i < highs.size(); ++i) {
        std::wcout << L"[prio] P_HIGH" << (i+1) << L": " << (total_h[i] / total_sum * 100) << L"%\n";
    }
    
    return 0;
}

static int cmd_pingpong(int argc, wchar_t** argv) {
    (void)argc; (void)argv;
    constexpr DWORD ITERATIONS = 100000;
    
    // Создаём серверный канал ДО запуска процессов
    // Примечание: в этой архитектуре worker server сам создаёт канал.
    // Здесь мы просто запускаем оба worker'а и ждём завершения.
    auto srv_pi = spawn_process(L".\\worker.exe pingpong server");
    auto cli_pi = spawn_process(L".\\worker.exe pingpong client");
    
    auto t0 = HiResTimer::now();
    wait_and_exit(srv_pi.process);
    wait_and_exit(cli_pi.process);
    auto t1 = HiResTimer::now();
    
    double elapsed_s = HiResTimer::to_seconds(t1 - t0);
    double exchanges_per_sec = ITERATIONS / elapsed_s;
    double us_per_exchange = (elapsed_s * 1e6) / ITERATIONS;
    
    std::wcout << std::fixed << std::setprecision(2);
    std::wcout << L"[pingpong] " << ITERATIONS << L" exchanges in " 
               << elapsed_s << L"s\n";
    std::wcout << L"[pingpong] " << exchanges_per_sec << L" exchanges/sec\n";
    std::wcout << L"[pingpong] ~" << us_per_exchange << L" us/exchange (upper bound)\n";
    return 0;
}

static int cmd_gantt(int argc, wchar_t** argv) {
    if (argc < 3) { std::wcerr << L"usage: lab1 gantt <jobs.txt>\n"; return 1; }
    
    auto jobs = parse_jobs_file(argv[2]);
    if (jobs.empty()) { std::wcerr << L"No jobs found\n"; return 1; }
    
    // 1. Запуск всех процессов
    struct RunningProc {
        Job job;
        ProcessInfo info;
        uint64_t last_cpu = 0;
        size_t phase_idx = 0;
        DWORD phase_remaining = 0;
    };
    
    std::vector<RunningProc> procs;
    for (const auto& job : jobs) {
        // Формируем cmdline для worker'а на основе фаз
        std::wstring cmdline = L".\\worker.exe";
        for (const auto& p : job.phases) {
            cmdline += L" " + p.type + L" " + std::to_wstring(p.ms);
        }
        
        auto pi = spawn_process(cmdline);
        procs.push_back({job, std::move(pi), 0, 0, 0});
        std::wcout << L"[gantt] Started " << job.name << L" (PID=" << pi.pid << L")\n";
    }
    
    // 2. Семплирование
    std::vector<std::wstring> gantt_lines(jobs.size());
    auto global_start = HiResTimer::now();
    const DWORD SAMPLE_MS = 15;
    
    bool any_alive = true;
    while (any_alive) {
        any_alive = false;
        std::this_thread::sleep_for(std::chrono::milliseconds(SAMPLE_MS));
        
        for (size_t i = 0; i < procs.size(); ++i) {
            auto& rp = procs[i];
            auto times = get_cpu_times(rp.info.process);
            uint64_t current_cpu = times.user_100ns + times.kernel_100ns;
            
            if (WaitForSingleObject(rp.info.process.get(), 0) == WAIT_OBJECT_0) {
                // Процесс завершился
                if (!rp.info.thread.valid()) { /* уже закрыли */ }
                gantt_lines[i] += L"|"; // Конец процесса
                rp.last_cpu = current_cpu;
            } else {
                any_alive = true;
                uint64_t delta = current_cpu - rp.last_cpu;
                rp.last_cpu = current_cpu;
                
                // Эвристика состояния: если CPU тикает — это CPU burst
                // Порог: если за 15мс набралось больше 10мс CPU времени (с учётом погрешности)
                if (delta > 50000) { // > 5ms in 100ns units
                    gantt_lines[i] += L"#";
                } else {
                    gantt_lines[i] += L".";
                }
            }
        }
    }
    
    // 3. Вывод диаграммы
    std::wcout << L"\n--- GANTT CHART ---\n";
    for (size_t i = 0; i < jobs.size(); ++i) {
        std::wcout << jobs[i].name << L": " << gantt_lines[i] << L"\n";
    }
    
    // 4. Метрики (Turnaround)
    auto global_end = HiResTimer::now();
    double total_duration_s = HiResTimer::to_seconds(global_end - global_start);
    
    std::wcout << L"\n--- METRICS ---\n";
    std::wcout << L"Total duration: " << std::fixed << std::setprecision(2) << total_duration_s << L"s\n";
    
    // Для точных метрик нужно было бы парсить вывод worker'ов или использовать более сложный семплер,
    // но для базовой лабы достаточно общей длительности.
    
    // Очистка хендлов
    for (auto& rp : procs) {
        wait_and_exit(rp.info.process);
    }
    
    return 0;
}

int wmain(int argc, wchar_t** argv) {
    try {
        if (argc < 2) {
            std::wcerr << L"usage: lab1 <run|spawn|pingpong|prio|gantt> ...\n";
            return 1;
        }
        std::wstring cmd = argv[1];
        
        if (cmd == L"run")        return cmd_run(argc, argv);
        if (cmd == L"spawn")      return cmd_spawn(argc, argv);     // ← Теперь внутри wmain
        if (cmd == L"pingpong")   return cmd_pingpong(argc, argv);  // ← Теперь внутри wmain
        if (cmd == L"prio")       return cmd_prio(argc, argv);
        if (cmd == L"gantt")      return cmd_gantt(argc, argv);

        std::wcerr << L"unknown command: " << cmd << L"\n";
        return 1;
    } catch (const std::exception& e) {
        std::wcerr << L"[lab1] error: " << e.what() << L"\n";
        return 1;
    }
}

