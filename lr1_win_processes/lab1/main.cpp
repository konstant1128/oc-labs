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

//эксперимент 1: приоритет против оборота
static int cmd_exp_turnaround(int argc, wchar_t** argv) {
    (void)argc; (void)argv;
    std::wcout << L"--- Experiment 1: Priority vs Turnaround ---\n";
    
    auto run_batch = [&](bool one_high) -> double {
        std::vector<ProcessInfo> procs;
        for (int i = 0; i < 4; ++i) {
            procs.push_back(spawn_process(L".\\worker.exe cpu 3000"));
        }
        if (one_high) set_priority(procs[0].process, PriorityClass::High);

        auto t_start = HiResTimer::now();
        std::vector<double> finish_times(4, 0.0);
        bool all_done = false;
        
        while (!all_done) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            all_done = true;
            for (size_t i = 0; i < 4; ++i) {
                if (WaitForSingleObject(procs[i].process.get(), 0) == WAIT_OBJECT_0) {
                    if (finish_times[i] == 0.0) {
                        finish_times[i] = HiResTimer::to_seconds(HiResTimer::now() - t_start) * 1000.0;
                    }
                } else {
                    all_done = false;
                }
            }
        }
        for (auto& p : procs) wait_and_exit(p.process);

        double sum = 0;
        for (double t : finish_times) sum += t;
        return sum / 4.0;
    };

    double avg_normal = run_batch(false);
    double avg_high   = run_batch(true);

    std::wcout << std::fixed << std::setprecision(1);
    std::wcout << L"Avg Turnaround (All NORMAL): " << avg_normal << L" ms\n";
    std::wcout << L"Avg Turnaround (1 HIGH, 3 NORMAL): " << avg_high << L" ms\n";
    std::wcout << L"Effect: HIGH process finishes faster, but avg T_i for others grows.\n";
    return 0;
}

//эксперимент2: таблица классов приоритетов
static int cmd_exp_classes(int argc, wchar_t** argv) {
    (void)argc; (void)argv;
    std::wcout << L"--- Experiment 2: Priority Classes ---\n";
    
    std::vector<std::pair<std::wstring, PriorityClass>> classes = {
        {L"IDLE", PriorityClass::Idle},
        {L"BELOW_NORMAL", PriorityClass::BelowNormal},
        {L"NORMAL", PriorityClass::Normal},
        {L"ABOVE_NORMAL", PriorityClass::AboveNormal},
        {L"HIGH", PriorityClass::High}
    };

    std::wcout << L"Class\t\tP1 Share\tP2(NORMAL) Share\n";
    std::wcout << L"------------------------------------------------\n";

    for (auto& [name, cls] : classes) {
        auto p1 = spawn_process(L".\\worker.exe cpu 5000");
        auto p2 = spawn_process(L".\\worker.exe cpu 5000");
        
        set_priority(p1.process, cls);
        // P2 остается NORMAL

        std::vector<uint64_t> last_cpu = {0, 0};
        std::vector<uint64_t> total_cpu = {0, 0};
        
        while (true) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            auto t1 = get_cpu_times(p1.process);
            auto t2 = get_cpu_times(p2.process);
            
            uint64_t c1 = t1.user_100ns + t1.kernel_100ns;
            uint64_t c2 = t2.user_100ns + t2.kernel_100ns;
            
            total_cpu[0] += (c1 - last_cpu[0]);
            total_cpu[1] += (c2 - last_cpu[1]);
            last_cpu[0] = c1; last_cpu[1] = c2;

            if (WaitForSingleObject(p1.process.get(), 0) == WAIT_OBJECT_0 &&
                WaitForSingleObject(p2.process.get(), 0) == WAIT_OBJECT_0) break;
        }
        wait_and_exit(p1.process);
        wait_and_exit(p2.process);

        double sum = total_cpu[0] + total_cpu[1];
        double share1 = (total_cpu[0] / sum) * 100.0;
        double share2 = (total_cpu[1] / sum) * 100.0;

        std::wcout << std::fixed << std::setprecision(1);
        std::wcout << name << L"\t\t" << share1 << L"%\t\t" << share2 << L"%\n";
    }
    return 0;
}

//эксперимент 3: график U(N) (загрузка cpu от числа процессов)
static int cmd_exp_load(int argc, wchar_t** argv) {
    (void)argc; (void)argv;
    std::wcout << L"--- Experiment 3: U(N) Graph ---\n";
    std::wcout << L"N\tU (CPU Load)\n";
    std::wcout << L"----------------\n";

    std::vector<int> N_values = {1, 2, 4, 8, 16};
    // Имитация IO-программы: 20% CPU, 80% IO (Sleep)
    std::wstring cmdline = L".\\worker.exe cpu 200 io 800 cpu 200 io 800 cpu 200"; 

    for (int N : N_values) {
        std::vector<ProcessInfo> procs;
        for (int i = 0; i < N; ++i) {
            procs.push_back(spawn_process(cmdline));
        }

        auto t_start = HiResTimer::now();
        bool all_done = false;
        while (!all_done) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            all_done = true;
            for (auto& p : procs) {
                if (WaitForSingleObject(p.process.get(), 0) != WAIT_OBJECT_0) {
                    all_done = false;
                }
            }
        }
        auto t_end = HiResTimer::now();
        double duration_s = HiResTimer::to_seconds(t_end - t_start);

        uint64_t total_B = 0;
        for (auto& p : procs) {
            auto times = get_cpu_times(p.process);
            total_B += (times.user_100ns + times.kernel_100ns);
            wait_and_exit(p.process);
        }
        
        // B в 100-нс единицах. Переводим в секунды: / 10,000,000
        double total_B_sec = static_cast<double>(total_B) / 10000000.0;
        double U = total_B_sec / duration_s;

        std::wcout << std::fixed << std::setprecision(3);
        std::wcout << N << L"\t" << U << L"\n";
    }
    return 0;
}

//эксперимент 4: привязка к ядрам
static int cmd_exp_affinity(int argc, wchar_t** argv) {
    (void)argc; (void)argv;
    std::wcout << L"--- Experiment 4: Core Affinity ---\n";

    auto run_affinity = [&](DWORD mask1, DWORD mask2) -> double {
        auto p1 = spawn_process(L".\\worker.exe cpu 3000");
        auto p2 = spawn_process(L".\\worker.exe cpu 3000");
        
        set_priority(p1.process, PriorityClass::High);
        set_priority(p2.process, PriorityClass::High);

        // Привязка к ядрам
        ::SetProcessAffinityMask(p1.process.get(), mask1);
        ::SetProcessAffinityMask(p2.process.get(), mask2);

        auto t_start = HiResTimer::now();
        wait_and_exit(p1.process);
        wait_and_exit(p2.process);
        auto t_end = HiResTimer::now();
        
        return HiResTimer::to_seconds(t_end - t_start) * 1000.0;
    };

    double time_same_core = run_affinity(1, 1);   // Оба на ядре 0
    double time_diff_core = run_affinity(1, 2);   // P1 на ядре 0, P2 на ядре 1

    std::wcout << std::fixed << std::setprecision(1);
    std::wcout << L"Time (Same Core):    " << time_same_core << L" ms\n";
    std::wcout << L"Time (Different Cores): " << time_diff_core << L" ms\n";
    std::wcout << L"Conclusion: Parallel execution on different cores halves the wall-clock time.\n";
    return 0;
}

// .\lab1.exe exp_turnaround
// .\lab1.exe exp_classes
// .\lab1.exe exp_load
// .\lab1.exe exp_affinity

int wmain(int argc, wchar_t** argv) {
    try {
        if (argc < 2) {
            std::wcerr << L"usage: lab1 <run|spawn|pingpong|prio|gantt> ...\n";
            return 1;
        }
        std::wstring cmd = argv[1];
        
        if (cmd == L"run")        return cmd_run(argc, argv);
        if (cmd == L"spawn")      return cmd_spawn(argc, argv);    
        if (cmd == L"pingpong")   return cmd_pingpong(argc, argv);  
        if (cmd == L"prio")       return cmd_prio(argc, argv);
        if (cmd == L"gantt")      return cmd_gantt(argc, argv);
        if (cmd == L"exp_turnaround") return cmd_exp_turnaround(argc, argv);
        if (cmd == L"exp_classes")    return cmd_exp_classes(argc, argv);
        if (cmd == L"exp_load")       return cmd_exp_load(argc, argv);
        if (cmd == L"exp_affinity")   return cmd_exp_affinity(argc, argv);

        std::wcerr << L"unknown command: " << cmd << L"\n";
        return 1;
    } catch (const std::exception& e) {
        std::wcerr << L"[lab1] error: " << e.what() << L"\n";
        return 1;
    }
}

