// core/pipe.h
#pragma once
#include "win_handle.h"
#include <string>
#include <cstdint>

// Режим работы канала
enum class PipeRole { Server, Client };

class NamedPipe {
    WinHandle h_;
    PipeRole role_;
public:
    NamedPipe() = default;
    
    // Создание серверного конца канала
    static NamedPipe create_server(const std::wstring& name);
    
    // Подключение к существующему каналу (клиент)
    static NamedPipe connect_client(const std::wstring& name);
    
    // Ожидание подключения клиента (для сервера)
    void wait_for_client();
    
    // Чтение/запись байтов
    bool read(void* buf, DWORD size, DWORD& bytes_read);
    bool write(const void* buf, DWORD size, DWORD& bytes_written);
    
    const WinHandle& handle() const { return h_; }
    PipeRole role() const { return role_; }
};