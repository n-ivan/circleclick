#include "wireless/Server.hpp"
#include "wireless/Status.hpp"
#include <arpa/inet.h>
#include <csignal>
#include <cstdio>
#include <filesystem>
#include <unistd.h>

int main()
{
    const std::string root = "build/manager-library";
    for (auto folder : {"/Songs", "/Skins", "/Import"})
        std::filesystem::create_directories(root + folder);

    std::signal(SIGPIPE, SIG_IGN);
    int listener = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(8181);
    int reuse = 1;
    if (listener < 0 || setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) ||
        bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) || listen(listener, 8)) {
        std::perror("Cannot listen on loopback");
        return 1;
    }
    std::atomic<bool> stop{false};
    wireless::Status status;
    std::puts("Local test library at http://127.0.0.1:8181/   Pair with 123456");
    std::fflush(stdout);
    bool ok = wireless::serve(listener, "127.0.0.1:8181", "123456", "local-test-session",
                              root, "build/romfs/web", stop, status);
    close(listener);
    return ok ? 0 : 1;
}
