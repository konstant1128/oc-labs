#include "exc.h"
#include <cstdio>

#ifndef EXCEPTION_GUARD_PAGE
#define EXCEPTION_GUARD_PAGE ((DWORD)0x80000001L)
#endif

ViolationInfo g_violation;

static jmp_buf g_jmp_env;
static bool    g_jmp_valid = false;
static PVOID   g_veh_handle = nullptr;

void exc_reset() {
    g_violation.raised = false;
    g_violation.code   = 0;
    g_violation.op     = 0;
    g_violation.addr   = nullptr;
}

static LONG WINAPI veh(EXCEPTION_POINTERS* ep) {
    DWORD code = ep->ExceptionRecord->ExceptionCode;

    if (code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_GUARD_PAGE) {
        g_violation.raised = true;
        g_violation.code   = code;

        if (code == EXCEPTION_ACCESS_VIOLATION) {
            g_violation.op   = ep->ExceptionRecord->ExceptionInformation[0];
            g_violation.addr = (void*)ep->ExceptionRecord->ExceptionInformation[1];

            if (g_violation.op == 8) {
                ep->ContextRecord->Rsp += 8;
            }
        } else {
            g_violation.op   = (ULONG_PTR)-1;
            g_violation.addr = (void*)ep->ExceptionRecord->ExceptionInformation[0];
        }

        if (g_jmp_valid) {
            g_jmp_valid = false;
            longjmp(g_jmp_env, 1);
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

void exc_install() {
    if (!g_veh_handle)
        g_veh_handle = AddVectoredExceptionHandler(1, veh);
}

void exc_uninstall() {
    if (g_veh_handle) {
        RemoveVectoredExceptionHandler(g_veh_handle);
        g_veh_handle = nullptr;
    }
}

bool safe_write8(void* addr, uint8_t value) {
    if (setjmp(g_jmp_env) == 0) {
        g_jmp_valid = true;
        *static_cast<volatile uint8_t*>(addr) = value;
        g_jmp_valid = false;
        return true;
    } else {
        g_jmp_valid = false;
        return false;
    }
}

bool safe_read8(void* addr, uint8_t& out) {
    if (setjmp(g_jmp_env) == 0) {
        g_jmp_valid = true;
        out = *static_cast<const volatile uint8_t*>(addr);
        g_jmp_valid = false;
        return true;
    } else {
        g_jmp_valid = false;
        return false;
    }
}

bool safe_exec(void* addr) {
    if (setjmp(g_jmp_env) == 0) {
        g_jmp_valid = true;
        ((void(*)(void))addr)();
        g_jmp_valid = false;
        return true;
    } else {
        g_jmp_valid = false;
        return false;
    }
}