// core/pipe.cpp
#include "pipe.h"
#include <stdexcept>
#include <system_error>

static void throw_last_error(const char* what) {
    DWORD err = ::GetLastError();
    throw std::system_error(err, std::system_category(), what);
}

NamedPipe NamedPipe::create_server(const std::wstring& name) {
    HANDLE h = ::CreateNamedPipeW(
        name.c_str(),
        PIPE_ACCESS_DUPLEX,       // Двунаправленный канал
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
        1,                        // Максимум 1 экземпляр
        4096,                     // Размер буфера вывода
        4096,                     // Размер буфера ввода
        0,                        // Таймаут по умолчанию
        nullptr                   // Безопасность по умолчанию
    );
    if (h == INVALID_HANDLE_VALUE) throw_last_error("CreateNamedPipeW");
    
    NamedPipe p;
    p.h_ = WinHandle(h);
    p.role_ = PipeRole::Server;
    return p;
}

NamedPipe NamedPipe::connect_client(const std::wstring& name) {
    // Ждём, пока сервер создаст канал
    if (!::WaitNamedPipeW(name.c_str(), NMPWAIT_WAIT_FOREVER))
        throw_last_error("WaitNamedPipeW");
        
    HANDLE h = ::CreateFileW(
        name.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        0, nullptr, OPEN_EXISTING, 0, nullptr
    );
    if (h == INVALID_HANDLE_VALUE) throw_last_error("CreateFileW (pipe client)");
    
    NamedPipe p;
    p.h_ = WinHandle(h);
    p.role_ = PipeRole::Client;
    return p;
}

void NamedPipe::wait_for_client() {
    if (role_ != PipeRole::Server) 
        throw std::logic_error("wait_for_client called on non-server pipe");
    if (!::ConnectNamedPipe(h_.get(), nullptr)) {
        DWORD err = ::GetLastError();
        if (err != ERROR_PIPE_CONNECTED) // Клиент уже подключился до ConnectNamedPipe
            throw_last_error("ConnectNamedPipe");
    }
}

bool NamedPipe::read(void* buf, DWORD size, DWORD& bytes_read) {
    return ::ReadFile(h_.get(), buf, size, &bytes_read, nullptr) != FALSE;
}

bool NamedPipe::write(const void* buf, DWORD size, DWORD& bytes_written) {
    return ::WriteFile(h_.get(), buf, size, &bytes_written, nullptr) != FALSE;
}