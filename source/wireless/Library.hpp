#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace practice {
class ChartIndex;
}

namespace wireless {

struct Response {
    int status = 200;
    std::string body;
    std::string file;
    std::string type = "application/json";
};

Response installStream(const std::string& root, const std::string& target, std::uint64_t length,
                       const std::function<bool(void*, std::size_t)>& readExact, std::atomic<bool>& stop);

Response handle(const std::string& root, const std::string& method, const std::string& target,
                const std::string& body, practice::ChartIndex& charts, std::atomic<bool>& stop);

}
