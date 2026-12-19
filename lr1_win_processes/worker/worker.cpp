// worker.cpp
// Использование:
//   worker cpu 500 io 200 cpu 100   — чередование фаз
//   worker pingpong server|client   — режим ping-pong (добавим позже)
//
// При старте выводит PID — это нужно родителю для диагностики.

#include <windows.h>
#include <iostream>
#include <string>
#include <vector>
#include <chrono>
#include <thread>
#include <cstdlib>
#include "../lab1/core/pipe.h"
#include "../lab1/core/win_handle.h"

static void burn_cpu(DWORD ms)
{
    // Активное ожидание: нагружаем CPU, чтобы GetProcessTimes тикал в user-time.
    auto start = std::chrono::steady_clock::now();
    volatile uint64_t sink = 0;
    while (true)
    {
        for (int i = 0; i < 10000; ++i)
            sink += i;
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::chrono::steady_clock::now() - start)
                           .count();
        if (static_cast<DWORD>(elapsed) >= ms)
            break;
    }
}

static void do_io(DWORD ms)
{
    // Пассивное ожидание - процесс уходит в состояние Waiting (IO).
    ::Sleep(ms);
}

// worker.cpp — замените содержимое wmain на это:
int wmain(int argc, wchar_t** argv) {
    std::wcout << L"[worker] PID=" << ::GetCurrentProcessId() << std::endl;

    if (argc < 2) {
        std::wcerr << L"usage: worker cpu <ms> [io <ms>] ... | worker pingpong server|client\n";
        return 1;
    }


    
    // === РЕЖИМ PINGPONG (проверяем ДО разбора cpu/io фаз) ===
    if (std::wstring(argv[1]) == L"pingpong") {
        if (argc < 3) {
            std::wcerr << L"usage: worker pingpong server|client\n";
            return 3;
        }
        std::wstring side = argv[2];
        std::wstring pipe_name = L"\\\\.\\pipe\\lab1_pingpong";
        constexpr DWORD ITERATIONS = 100000;
        char byte = 'A';
        DWORD transferred = 0;

        // Подключаем заголовки прямо здесь, если ещё не подключены сверху
        // #include "../lab1/core/pipe.h"  ← должно быть в начале файла!

        if (side == L"server") {
            auto pipe = NamedPipe::create_server(pipe_name);
            std::wcout << L"[worker-pingpong] server waiting...\n" << std::flush;
            pipe.wait_for_client();
            std::wcout << L"[worker-pingpong] server connected\n" << std::flush;
            for (DWORD i = 0; i < ITERATIONS; ++i) {
                pipe.write(&byte, 1, transferred);
                pipe.read(&byte, 1, transferred);
            }
        } else if (side == L"client") {
            auto pipe = NamedPipe::connect_client(pipe_name);
            std::wcout << L"[worker-pingpong] client connected\n" << std::flush;
            for (DWORD i = 0; i < ITERATIONS; ++i) {
                pipe.read(&byte, 1, transferred);
                pipe.write(&byte, 1, transferred);
            }
        } else {
            std::wcerr << L"unknown side: " << side << L"\n";
            return 3;
        }
        return 0;
    }

    // === ОБЫЧНЫЙ РЕЖИМ CPU/IO ФАЗ ===
    for (int i = 1; i + 1 < argc; i += 2) {
        std::wstring kind = argv[i];
        DWORD ms = static_cast<DWORD>(std::wcstoul(argv[i + 1], nullptr, 10));
        if (kind == L"cpu") {
            burn_cpu(ms);
        } else if (kind == L"io") {
            do_io(ms);
        } else {
            std::wcerr << L"unknown phase: " << kind << L"\n";
            return 2;
        }
    }
    return 0;
}