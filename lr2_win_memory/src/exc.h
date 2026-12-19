#pragma once
#include <windows.h>
#include <cstdint>
#include <csetjmp>

struct ViolationInfo {
    bool      raised = false;
    DWORD     code   = 0;
    ULONG_PTR op     = 0;
    void*     addr   = nullptr;
};

extern ViolationInfo g_violation;

void exc_install();
void exc_uninstall();
void exc_reset();

bool safe_write8(void* addr, uint8_t value);
bool safe_read8 (void* addr, uint8_t& out);
bool safe_exec  (void* addr);