#pragma once

#include <atomic>
#include <string>

namespace wireless {

struct Response {
    int status = 200;
    std::string body;
    std::string file;
    std::string type = "application/json";
};

Response handle(const std::string& root, const std::string& method, const std::string& target,
                const std::string& body, std::atomic<bool>& stop);

}
