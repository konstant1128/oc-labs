#pragma once
#include <string>

namespace util {

void         InitConsoleUtf8();                        // UTF-8 ввод/вывод консоли
std::string  ToUtf8(const std::wstring& w);
std::wstring ToWide(const std::string& s);
std::string  WinErrorText(unsigned long code);         // FormatMessageW -> UTF-8
std::string  LastErrorText();
std::string  FmtBytes(double bytes);                   // "1.00 MiB"
std::string  FmtMs(double ms);                         // "1234.5 ms"

} // namespace util