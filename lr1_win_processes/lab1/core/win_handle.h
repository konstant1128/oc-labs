#pragma once
#include <windows.h>

// RAII-обёртка над HANDLE.
// Принцип: "дескриптор — это ресурс, а ресурс должен освобождаться
// в деструкторе своего владельца" (C++ Core Guidelines R.1–R.5).
class WinHandle {
    HANDLE h_ = INVALID_HANDLE_VALUE;
public:
    WinHandle() noexcept = default;
    explicit WinHandle(HANDLE h) noexcept : h_(h) {}

    ~WinHandle() noexcept {
        if (h_ != INVALID_HANDLE_VALUE && h_ != nullptr) {
            ::CloseHandle(h_);
        }
    }

    // Запрет копирования — дескриптор уникален.
    WinHandle(const WinHandle&) = delete;
    WinHandle& operator=(const WinHandle&) = delete;

    // Семантика перемещения — "кража" владения.
    WinHandle(WinHandle&& other) noexcept : h_(other.h_) {
        other.h_ = INVALID_HANDLE_VALUE;
    }
    WinHandle& operator=(WinHandle&& other) noexcept {
        if (this != &other) {
            if (h_ != INVALID_HANDLE_VALUE) ::CloseHandle(h_);
            h_ = other.h_;
            other.h_ = INVALID_HANDLE_VALUE;
        }
        return *this;
    }

    HANDLE get() const noexcept { return h_; }
    bool   valid() const noexcept {
        return h_ != INVALID_HANDLE_VALUE && h_ != nullptr;
    }

    // Явное освобождение (нужно редко, но для эксперимента с "зомби" пригодится).
    HANDLE release() noexcept {
        HANDLE tmp = h_;
        h_ = INVALID_HANDLE_VALUE;
        return tmp;
    }
};