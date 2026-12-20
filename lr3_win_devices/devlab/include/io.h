#pragma once
#include "report.h"
#include "proto.h"
#include <string>

namespace io {

enum class Mode { Poll, Block, Async };

struct RecvRequest {
    std::wstring  pipe  = proto::kDevicePipe;
    std::uint64_t bytes = 1024 * 1024;
    int           poll_period_ms = 10;   // используется только Mode::Poll
    std::uint32_t chunk = proto::kDeviceChunk;
};

// Внутри io.cpp: recv_poll / recv_block / recv_async имеют ЕДИНУЮ сигнатуру
//   report::Report recv_x(HANDLE, const RecvRequest&)
// и вызываются через таблицу указателей под одним измерительным каркасом.
report::Report Receive(Mode mode, const RecvRequest& req);

struct CopyRequest {
    std::wstring  src, dst;
    std::uint32_t chunk = proto::kCopyChunk;
    int           inflight = proto::kMaxInflight;
};
report::Report Copy(const CopyRequest& req, bool async);

}