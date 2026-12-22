#pragma once

#include "storage/ChartIndex.hpp"
#include <atomic>
#include <string>

namespace wireless {

class Status;

// Pass charts that are already loaded to avoid reading them again for the library page.
// Returns true when stopped. The caller must keep the listening socket open until this returns.
bool serve(int listeningSocket, const std::string& host, const std::string& code,
           const std::string& token, const std::string& root, const std::string& webRoot,
           std::atomic<bool>& stop, Status& status, practice::ChartIndex charts = {});

} // namespace wireless
