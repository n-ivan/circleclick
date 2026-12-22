#include "core/WirelessMode.hpp"
#include "wireless/Server.hpp"
#include "storage/Paths.hpp"
#include <arpa/inet.h>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <malloc.h>
#include <unistd.h>
#include <utility>

namespace practice {

namespace {

const std::string webRoot = "romfs:/web";
constexpr u32 socBufferSize = 1024 * 1024;

bool credentials(std::string& code, std::string& token)
{
    if (R_FAILED(psInit()))
        return false;

    constexpr u32 codeCount = 1000000;
    // Reject the partial range at the top so every six-digit code is equally likely.
    constexpr u32 limit = UINT32_MAX / codeCount * codeCount;
    u32 number = 0;
    Result result;
    do {
        result = PS_GenerateRandomBytes(&number, sizeof(number));
    } while (R_SUCCEEDED(result) && number >= limit);

    std::array<unsigned char, 16> bytes{};
    if (R_SUCCEEDED(result))
        result = PS_GenerateRandomBytes(bytes.data(), bytes.size());
    psExit();
    if (R_FAILED(result))
        return false;

    char digits[7];
    std::snprintf(digits, sizeof(digits), "%06u", unsigned(number % codeCount));
    code = digits;
    constexpr char hex[] = "0123456789abcdef";
    token.clear();
    for (auto byte : bytes) {
        token += hex[byte >> 4];
        token += hex[byte & 15];
    }
    return true;
}

}

WirelessMode::~WirelessMode()
{
    close();
}

const char* WirelessMode::start(const std::vector<Beatmap>& songs)
{
    stop = false;
    ended = Completion::Pending;
    status.reset();
    shown = {};
    if (!credentials(code, token))
        return "Could not generate a pairing code";

    auto fail = [this](const char* message) {
        release();
        return message;
    };

    auto* buffer = static_cast<u32*>(memalign(0x1000, socBufferSize));
    if (!buffer)
        return fail("Could not allocate wireless memory");
    if (R_FAILED(socInit(buffer, socBufferSize))) {
        std::free(buffer);
        return fail("Could not initialize wireless networking");
    }
    socBuffer = buffer;

    in_addr wifi{};
    wifi.s_addr = gethostid();
    if (wifi.s_addr == INADDR_ANY || wifi.s_addr == INADDR_NONE)
        return fail("Connect the 3DS to Wi-Fi and try again");

    auto socketError = [&](const char* operation) {
        // Storage retains the message after the network session is released.
        static char message[64];
        std::snprintf(message, sizeof(message), "Wi-Fi %s failed (errno %d)", operation, errno);
        return fail(message);
    };
    // Pause StreetPass and other background wireless use while songs transfer.
    if (R_SUCCEEDED(ndmuInit())) {
        prioritized = R_SUCCEEDED(NDMU_EnterExclusiveState(NDM_EXCLUSIVE_STATE_INFRASTRUCTURE));
        if (!prioritized)
            ndmuExit();
    }
    listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0)
        return socketError("socket");
    // Connections inherit this. A larger window keeps data arriving during SD writes.
    // Transfers still work with the default size, so a failure doesn't matter.
    const int receiveSize = 32 * 1024;
    setsockopt(listener, SOL_SOCKET, SO_RCVBUF, &receiveSize, sizeof(receiveSize));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    // Port zero worked in Azahar but the console returned EINVAL on bind.
    for (unsigned port = 8080; ; ++port) {
        address.sin_port = htons(port);
        if (bind(listener, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0)
            break;
        if (errno != EADDRINUSE || port == 8089)
            return socketError("bind");
    }
    if (listen(listener, 4) < 0)
        return socketError("listen");

    char ip[INET_ADDRSTRLEN];
    if (!inet_ntop(AF_INET, &wifi, ip, sizeof(ip)))
        return fail("Could not read the wireless address");
    host = std::string(ip) + ":" + std::to_string(ntohs(address.sin_port));

    charts = ChartIndex(songs, paths::songs);
    worker = threadCreate([](void* context) {
        auto& session = *static_cast<WirelessMode*>(context);
        const bool ok = wireless::serve(session.listener, session.host, session.code,
                                        session.token, paths::root, webRoot, session.stop, session.status,
                                        std::move(session.charts));
        threadExit(ok ? 0 : 1);
    }, this, 128 * 1024, 0x32, -1, false);
    if (!worker)
        return fail("Could not start wireless transfer");
    return nullptr;
}

WirelessMode::Completion WirelessMode::poll()
{
    status.read(shown);
    if (ended != Completion::Pending)
        return std::exchange(ended, Completion::Pending);
    ended = finish(0);
    return Completion::Pending;
}

WirelessMode::Completion WirelessMode::close()
{
    requestStop();
    return finish(UINT64_MAX);
}

WirelessMode::Completion WirelessMode::finish(u64 timeout)
{
    if (!worker || threadJoin(worker, timeout) != 0)
        return Completion::Pending;
    auto completion = threadGetExitCode(worker) == 0 ? Completion::Stopped : Completion::Failed;
    threadFree(worker);
    worker = nullptr;
    release();
    return completion;
}

void WirelessMode::release()
{
    if (listener >= 0) {
        ::close(listener);
        listener = -1;
    }
    if (std::exchange(prioritized, false)) {
        NDMU_LeaveExclusiveState();
        ndmuExit();
    }
    if (socBuffer) {
        socExit();
        std::free(socBuffer);
        socBuffer = nullptr;
    }
    charts = {};
    host.clear();
    code.clear();
    token.clear();
}

}
