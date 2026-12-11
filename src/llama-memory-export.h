#pragma once
#include "llama-memory-restore.h"
#include "llama-storage-workspace.h"
#include <stdexcept>

// Scope-local reservations: declare before the temporary containers they cover
// so release happens after those containers (and all synchronous borrowers).
// Used by size-only serializers too, inside their existing exception boundary.
inline llama_storage::workspace_ticket llama_export_workspace(const llama_restore_metadata_size &size) {
    if (!size.bytes) { return {}; }
    auto result=llama_storage::shared_workspace().try_acquire(size.bytes);
    if (!result) { throw std::runtime_error("snapshot export metadata exceeds shared workspace"); }
    return result;
}
