#pragma once
// Private C++ runtime API. All storage/hash/export users share the ONE budget
// in llama.dll; constructing worker-local192MiB pools is not permitted.
#include "llama-storage.h"
#include <cstdint>
#include <utility>

namespace llama_storage {
constexpr uint64_t workspace_limit_bytes=192ull*1024*1024;
struct workspace_stats {
    uint64_t limit_bytes=workspace_limit_bytes;
    uint64_t reserved_bytes=0;
    uint64_t peak_reserved_bytes=0;
};
class workspace;
LLAMA_API workspace & shared_workspace() noexcept;

class workspace_ticket {
    friend class workspace;
    uint64_t bytes_=0;
    explicit workspace_ticket(uint64_t bytes) noexcept : bytes_(bytes) {}
public:
    workspace_ticket() noexcept=default;
    workspace_ticket(const workspace_ticket &)=delete;
    workspace_ticket & operator=(const workspace_ticket &)=delete;
    workspace_ticket(workspace_ticket && other) noexcept : bytes_(std::exchange(other.bytes_,0)) {}
    workspace_ticket & operator=(workspace_ticket && other) noexcept {
        if(this!=&other){reset();bytes_=std::exchange(other.bytes_,0);}return *this;
    }
    LLAMA_API ~workspace_ticket();
    LLAMA_API void reset() noexcept;
    explicit operator bool() const noexcept {return bytes_!=0;}
    uint64_t bytes() const noexcept {return bytes_;}
};

class workspace {
    friend workspace & shared_workspace() noexcept;
    workspace()=default;
public:
    // Reserve BEFORE allocating buffers, descriptors, hash objects or workers.
    // The ticket must outlive every borrowing I/O/hash/copy operation. Release
    // only after all those operations complete or cancellation drains them.
    LLAMA_API workspace_ticket try_acquire(uint64_t bytes) noexcept;
    LLAMA_API workspace_ticket acquire(uint64_t bytes,llama_storage_abort_callback abort=nullptr,void * data=nullptr) noexcept;
    LLAMA_API workspace_stats snapshot() const noexcept;
};
}
