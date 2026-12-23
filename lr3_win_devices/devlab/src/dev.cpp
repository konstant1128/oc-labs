// Шаг 1: карта устройств и открытие объектов.
// Дескрипторы живут только здесь: открыли, сняли информацию, закрыли.

#include "dev.h"
#include "util.h"

#include <windows.h>

#include <algorithm>
#include <cwchar>
#include <cwctype>
#include <string>
#include <vector>

namespace dev {
namespace {

std::string DriveTypeText(UINT t) {
    switch (t) {
    case DRIVE_REMOVABLE: return "removable";
    case DRIVE_FIXED:     return "fixed";
    case DRIVE_REMOTE:    return "network";
    case DRIVE_CDROM:     return "cdrom";
    case DRIVE_RAMDISK:   return "ramdisk";
    default:              return "unknown";
    }
}

std::wstring Target(const std::wstring& name) {
    std::vector<wchar_t> buf(1024);
    for (;;) {
        const DWORD n = QueryDosDeviceW(name.c_str(), buf.data(), static_cast<DWORD>(buf.size()));
        if (n > 0) return std::wstring(buf.data());
        if (GetLastError() != ERROR_INSUFFICIENT_BUFFER) return L"(нет связи)";
        buf.resize(buf.size() * 2);
    }
}

// Умный резолвер: отличает файлы от устройств без лишних префиксов.
std::wstring NormalizePath(const std::wstring& path) {
    // 1. Уже в пространстве устройств
    if (path.rfind(L"\\\\.\\", 0) == 0 || path.rfind(L"\\\\?\\", 0) == 0) {
        return path;
    }

    // 2. Содержит слэши - это 100% файловый путь (абсолютный или относительный)
    if (path.find(L'\\') != std::wstring::npos || path.find(L'/') != std::wstring::npos) {
        return path;
    }

    // 3. Содержит точку - скорее всего файл с расширением (devlab.exe, file.txt)
    if (path.find(L'.') != std::wstring::npos) {
        return path;
    }

    // 4. Буква с двоеточием (C:) - это том, нужен префикс устройства
    if (path.length() == 2 && std::iswalpha(path[0]) && path[1] == L':') {
        return L"\\\\.\\" + path;
    }

    // 5. Приводим к верхнему регистру для проверки известных имен
    std::wstring upper = path;
    std::transform(upper.begin(), upper.end(), upper.begin(), ::towupper);

    // 6. Зарезервированные DOS-имена устройств
    if (upper == L"CON" || upper == L"PRN" || upper == L"AUX" || upper == L"NUL") {
        return L"\\\\.\\" + path;
    }

    // 7. Паттерны COMx, LPTx, PhysicalDriveX
    if (upper.rfind(L"COM", 0) == 0 || upper.rfind(L"LPT", 0) == 0 || upper.rfind(L"PHYSICALDRIVE", 0) == 0) {
        return L"\\\\.\\" + path;
    }

    // 8. Неизвестное короткое имя. По умолчанию считаем файлом в текущей папке.
    return path;
}

} // namespace

std::vector<Entry> Map() {
    std::vector<Entry> out;

    wchar_t letters[512] = {};
    if (GetLogicalDriveStringsW(512, letters) > 0) {
        for (const wchar_t* p = letters; *p; p += std::wcslen(p) + 1) {
            const std::wstring root(p);
            const std::wstring dos = root.substr(0, 2);
            Entry e;
            e.name = dos;
            e.kind = std::string("volume/") + DriveTypeText(GetDriveTypeW(root.c_str()));
            e.target = Target(dos);
            out.push_back(std::move(e));
        }
    }

    std::vector<wchar_t> buf(16384);
    for (;;) {
        const DWORD got = QueryDosDeviceW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (got > 0) break;
        if (GetLastError() != ERROR_INSUFFICIENT_BUFFER) return out;
        buf.resize(buf.size() * 2);
    }
    for (const wchar_t* p = buf.data(); *p; p += std::wcslen(p) + 1) {
        const std::wstring name(p);
        const bool com  = name.rfind(L"COM", 0) == 0;
        const bool lpt  = name.rfind(L"LPT", 0) == 0;
        const bool phys = name.rfind(L"PhysicalDrive", 0) == 0;
        if (!com && !lpt && !phys) continue;
        Entry e;
        e.name = name;
        e.kind = com ? "serial" : (lpt ? "parallel" : "disk");
        e.target = Target(name);
        out.push_back(std::move(e));
    }

    std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) {
        if (a.kind != b.kind) return a.kind < b.kind;
        return a.name < b.name;
    });
    return out;
}

OpenResult Open(const std::wstring& path, bool overlapped) {
    OpenResult r;
    r.overlapped = overlapped;

    std::wstring full = NormalizePath(path);
    r.resolved = full;

    // FILE_FLAG_BACKUP_SEMANTICS нужен, чтобы CreateFile мог открывать папки
    const DWORD flags = FILE_ATTRIBUTE_NORMAL | FILE_FLAG_BACKUP_SEMANTICS | 
                        (overlapped ? FILE_FLAG_OVERLAPPED : 0);

    HANDLE h = CreateFileW(full.c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, flags, nullptr);
    r.access = "GENERIC_READ";

    if (h == INVALID_HANDLE_VALUE && GetLastError() == ERROR_ACCESS_DENIED) {
        h = CreateFileW(full.c_str(), FILE_READ_ATTRIBUTES,
                        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                        OPEN_EXISTING, flags, nullptr);
        r.access = "FILE_READ_ATTRIBUTES (fallback, нет прав администратора)";
    }
    if (h == INVALID_HANDLE_VALUE) {
        r.error = util::LastErrorText();
        return r;
    }

    r.file_type = GetFileType(h);
    switch (r.file_type) {
    case FILE_TYPE_DISK:   r.type_name = "DISK (файл, том или папка)"; break;
    case FILE_TYPE_CHAR:   r.type_name = "CHAR (порт, консоль...)";    break;
    case FILE_TYPE_PIPE:   r.type_name = "PIPE (канал)";               break;
    case FILE_TYPE_REMOTE: r.type_name = "REMOTE";                     break;
    default:               r.type_name = "UNKNOWN";                    break;
    }
    if (r.file_type == FILE_TYPE_UNKNOWN && GetLastError() != NO_ERROR)
        r.error = util::LastErrorText();

    r.ok = true;
    CloseHandle(h);
    return r;
}

} // namespace dev