#include "core/WirelessMode.hpp"
#include "wireless/Server.hpp"
#include <arpa/inet.h>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <malloc.h>
#include <unistd.h>

namespace practice {

namespace {

const std::string root = "sdmc:/3ds/circleclick";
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

const char* WirelessMode::start()
{
    stop = false;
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

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = gethostid();
    if (address.sin_addr.s_addr == INADDR_ANY || address.sin_addr.s_addr == INADDR_NONE)
        return fail("Connect the 3DS to Wi-Fi and try again");

    listener = socket(AF_INET, SOCK_STREAM, 0);
    auto* socketAddress = reinterpret_cast<sockaddr*>(&address);
    socklen_t length = sizeof(address);
    if (listener < 0 || bind(listener, socketAddress, length) < 0 ||
        listen(listener, 4) < 0 || getsockname(listener, socketAddress, &length) < 0)
        return fail("Could not open a wireless listening socket");

    char ip[INET_ADDRSTRLEN];
    if (!inet_ntop(AF_INET, &address.sin_addr, ip, sizeof(ip)))
        return fail("Could not read the wireless address");
    host = std::string(ip) + ":" + std::to_string(ntohs(address.sin_port));

    worker = threadCreate([](void* context) {
        auto& session = *static_cast<WirelessMode*>(context);
        const bool ok = wireless::serve(session.listener, session.host, session.code,
                                        session.token, root, webRoot, session.stop);
        threadExit(ok ? 0 : 1);
    }, this, 128 * 1024, 0x32, -1, false);
    if (!worker)
        return fail("Could not start wireless transfer");
    return nullptr;
}

WirelessMode::Completion WirelessMode::poll()
{
    return finish(0);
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
    if (socBuffer) {
        socExit();
        std::free(socBuffer);
        socBuffer = nullptr;
    }
    host.clear();
    code.clear();
    token.clear();
}

}
