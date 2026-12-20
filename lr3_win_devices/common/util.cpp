#include "util.h"
#include <windows.h>   // windows.h живёт только в .cpp - заголовок остаётся чистым
#include <cstdio>

namespace util {

void InitConsoleUtf8() {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
}

std::string ToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()),
                                nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()),
                        s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring ToWide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string WinErrorText(unsigned long code) {
    wchar_t* buf = nullptr;
    DWORD n = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, code, 0, reinterpret_cast<LPWSTR>(&buf), 0, nullptr);
    std::string msg = n ? ToUtf8(std::wstring(buf, n)) : "unknown error";
    if (buf) LocalFree(buf);
    while (!msg.empty() && (msg.back() == '\n' || msg.back() == '\r')) msg.pop_back();
    char tail[48];
    std::snprintf(tail, sizeof tail, " (code %lu)", code);
    return msg + tail;
}

std::string LastErrorText() { return WinErrorText(GetLastError()); }

std::string FmtBytes(double bytes) {
    char b[64];
    if (bytes >= 1024.0 * 1024.0) std::snprintf(b, sizeof b, "%.2f MiB", bytes / (1024.0 * 1024.0));
    else if (bytes >= 1024.0)     std::snprintf(b, sizeof b, "%.2f KiB", bytes / 1024.0);
    else                          std::snprintf(b, sizeof b, "%.0f B", bytes);
    return b;
}

std::string FmtMs(double ms) {
    char b[64];
    std::snprintf(b, sizeof b, "%.1f ms", ms);
    return b;
}

} // namespace util