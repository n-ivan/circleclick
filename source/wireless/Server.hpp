#pragma once

#include <atomic>
#include <string>

namespace wireless {

// Returns true when stopped. The caller must keep the listening socket open until this returns.
bool serve(int listeningSocket, const std::string& host, const std::string& code,
           const std::string& token, const std::string& root, const std::string& webRoot,
           std::atomic<bool>& stop);

} // namespace wireless
