#pragma once

#include "memory_store.hpp"

#include <string>

namespace plainroot::agent_memory {

int run_unix_server(const std::string& socket_path, MemoryStore& store);

}  // namespace plainroot::agent_memory
