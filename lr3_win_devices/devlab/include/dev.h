#pragma once
#include <string>
#include <vector>

namespace dev {
    struct Entry {
        std::wstring name;
        std::wstring target;
        std::string kind;
    };
    std::vector<Entry> Map();

    struct OpenResult {
        bool ok = false;
        bool overlapped = false;
        unsigned long file_type = 0;
        std::string type_name;
        std::string access;
        std::wstring resolved;
        std::string error;
    };
    OpenResult Open(const std::wstring& path, bool overlapped);
    
}