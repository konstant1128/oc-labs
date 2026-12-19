#pragma once
#include <windows.h>

class HiResTimer {
public:
    static long long now() noexcept {
        LARGE_INTEGER c;
        ::QueryPerformanceCounter(&c);
        return c.QuadPart;
    }

    static double to_seconds(long long ticks) noexcept {
        static const double freq = []() -> double {
            LARGE_INTEGER f;
            ::QueryPerformanceFrequency(&f);
            return static_cast<double>(f.QuadPart);
        }();
        // Явное приведение к double ДО деления
        return static_cast<double>(ticks) / freq;
    }
};