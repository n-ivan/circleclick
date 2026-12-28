#include <doctest/doctest.h>

#include "wireless/Library.hpp"
#include "wireless/Server.hpp"
#include "wireless/Status.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string_view>
#include <thread>

#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace {

using namespace std::chrono_literals;
namespace fs = std::filesystem;

constexpr const char* code = "123456";
constexpr const char* token = "fake-session-token";
const std::string auth = std::string("Authorization: Bearer ") + token + "\r\n";
const std::string plain = "Content-Type: text/plain; charset=UTF-8\r\n";
const std::string binary = "Content-Type: application/octet-stream\r\n";
const std::string installTarget = "/api/install?name=My%20Song.osz";
const std::string form = "kind=chart&song=A%26B&chart=Hard+Mix.osu";
const std::string fileBytes = std::string("PK\0\377", 4) + std::string(40 * 1024, '\x83');
const std::string streamBytes = "CCS1" + fileBytes;
std::atomic<bool> installStarted{false};
const std::string library = R"({"songs":[],"archives":[],"usage":{"songs":0,"cache":0,"settings":0,"scores":0,"archives":0,"free":0}})";

struct Socket {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);

    Socket()
    {
        REQUIRE(fd >= 0);
    }

    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    ~Socket() { close(fd); }
};

struct Sandbox {
    fs::path path;

    Sandbox()
    {
        auto name = (fs::temp_directory_path() / "circleclick-server-XXXXXX").string();
        REQUIRE(mkdtemp(name.data()) != nullptr);
        path = name;
    }

    ~Sandbox()
    {
        std::error_code error;
        fs::remove_all(path, error);
    }
};

void writeFile(const fs::path& path, const std::string& bytes)
{
    std::ofstream stream(path, std::ios::binary);
    REQUIRE(stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size())).good());
}

struct Server {
    Sandbox sandbox;
    Socket listener;
    sockaddr_in address{};
    std::string host;
    std::atomic<bool> stop{false};
    bool result = false;
    wireless::Status status;
    int originalFlags;
    std::thread thread;

    Server()
        : originalFlags(fcntl(listener.fd, F_GETFL))
    {
        REQUIRE(originalFlags >= 0);
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        REQUIRE(bind(listener.fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0);
        REQUIRE(listen(listener.fd, 8) == 0);
        socklen_t size = sizeof(address);
        REQUIRE(getsockname(listener.fd, reinterpret_cast<sockaddr*>(&address), &size) == 0);
        host = "127.0.0.1:" + std::to_string(ntohs(address.sin_port));
        fs::create_directory(sandbox.path / "web");
        thread = std::thread([this] {
            result = wireless::serve(listener.fd, host, code, token, sandbox.path.string(),
                                     (sandbox.path / "web").string() + '/', stop, status);
        });
    }

    ~Server() { finish(); }

    wireless::Status::Snapshot shown() const
    {
        wireless::Status::Snapshot snapshot;
        status.read(snapshot);
        return snapshot;
    }

    // Waits for the server thread to catch up with what a client has sent.
    bool waitForReceived(std::uint64_t bytes) const
    {
        const auto deadline = std::chrono::steady_clock::now() + 2s;
        while (std::chrono::steady_clock::now() < deadline) {
            const auto now = shown();
            if (now.receiving && now.received == bytes)
                return true;
            std::this_thread::sleep_for(5ms);
        }
        return false;
    }

    void finish()
    {
        stop = true;
        if (thread.joinable())
            thread.join();
    }

    void connectClient(const Socket& client) const
    {
        const timeval timeout{6, 0};
        REQUIRE(setsockopt(client.fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == 0);
        REQUIRE(setsockopt(client.fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) == 0);
#if defined(SO_NOSIGPIPE) && !defined(MSG_NOSIGNAL)
        const int enabled = 1;
        REQUIRE(setsockopt(client.fd, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled)) == 0);
#endif
        REQUIRE(connect(client.fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0);
    }

    std::string start(std::string_view method, std::string_view target) const
    {
        return std::string(method) + ' ' + std::string(target) + " HTTP/1.1\r\nHost: " + host + "\r\n";
    }
};

void sendAll(const Socket& client, std::string_view bytes)
{
#ifdef MSG_NOSIGNAL
    constexpr int flags = MSG_NOSIGNAL;
#else
    constexpr int flags = 0;
#endif
    while (!bytes.empty()) {
        const auto count = send(client.fd, bytes.data(), bytes.size(), flags);
        REQUIRE(count > 0);
        bytes.remove_prefix(static_cast<std::size_t>(count));
    }
}

struct Reply {
    std::string wire;
    int status;
    std::string body;

    std::string header(const std::string& name) const
    {
        const auto start = wire.find("\r\n" + name + ": ");
        const auto split = wire.find("\r\n\r\n");
        if (start == std::string::npos || start >= split)
            return {};
        const auto value = start + name.size() + 4;
        return wire.substr(value, wire.find("\r\n", value) - value);
    }
};

Reply readReply(const Socket& client)
{
    std::string data;
    std::array<char, 4096> buffer{};
    for (;;) {
        const auto count = recv(client.fd, buffer.data(), buffer.size(), 0);
        if (count == 0)
            break;
        REQUIRE(count > 0);
        data.append(buffer.data(), static_cast<std::size_t>(count));
    }
    REQUIRE(data.substr(0, 9) == "HTTP/1.1 ");
    const auto split = data.find("\r\n\r\n");
    REQUIRE(split != std::string::npos);
    Reply reply{data, std::stoi(data.substr(9, 3)), data.substr(split + 4)};
    CHECK(reply.header("Connection") == "close");
    if (reply.status != 304)
        CHECK(reply.header("Content-Length") == std::to_string(reply.body.size()));
    return reply;
}

Reply requestReply(const Server& server, const std::string& request)
{
    Socket client;
    server.connectClient(client);
    sendAll(client, request);
    REQUIRE(shutdown(client.fd, SHUT_WR) == 0);
    return readReply(client);
}

Reply post(const Server& server, std::string_view target, const std::string& headers,
           const std::string& body)
{
    return requestReply(server, server.start("POST", target) + headers
        + "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
}

void checkError(const Reply& reply, int status)
{
    CHECK(reply.status == status);
    CHECK(reply.header("Content-Type") == "application/json");
    CHECK(reply.header("Cache-Control") == "no-store");
    CHECK(reply.body.find("{\"error\":\"") == 0);
}

} // namespace

namespace wireless {

Response handle(const std::string& root, const std::string& method, const std::string& target,
                const std::string& body, practice::ChartIndex&, std::atomic<bool>&)
{
    if (method == "GET" && target == "/api/library" && body.empty())
        return {200, library, {}, "application/json"};
    if (method == "GET" && target == "/api/art?song=A%26B" && body.empty())
        return {200, {}, root + "/art.png", "image/png"};
    if (method == "POST" && target == "/api/delete" && body == form)
        return {200, R"({"ok":true})", {}, "application/json"};
    return {404, R"({"error":"Unknown endpoint"})", {}, "application/json"};
}

Response installStream(const std::string&, const std::string& target, std::uint64_t length,
                       const std::function<bool(void*, std::size_t)>& readExact, std::atomic<bool>&)
{
    installStarted.store(true);
    std::array<char, 4> magic{};
    if (length < magic.size() || !readExact(magic.data(), magic.size()))
        return {422, R"({"error":"Incomplete stream"})", {}, "application/json"};
    std::string payload(static_cast<std::size_t>(length - magic.size()), '\0');
    if (!readExact(payload.data(), payload.size()))
        return {422, R"({"error":"Incomplete stream"})", {}, "application/json"};
    char extra;
    if (readExact(&extra, 1) || std::string_view(magic.data(), magic.size()) != "CCS1" || payload != fileBytes)
        return {500, R"({"error":"Unexpected stream bytes"})", {}, "application/json"};
    if (target == "/api/install?name=duplicate.osz")
        return {409, R"({"error":"Duplicate"})", {}, "application/json"};
    if (target != installTarget)
        return {404, R"({"error":"Unknown endpoint"})", {}, "application/json"};
    return {200, R"({"ok":true})", {}, "application/json"};
}

} // namespace wireless

TEST_CASE("Wireless serves only its RomFS allowlist and privately revalidates importer files")
{
    Server server;
    const auto web = server.sandbox.path / "web";
    for (const auto* name : {"index.html", "app.js", "style.css", "logo.png", "importer.js", "worker.js", "decoder.js", "decoder.wasm.gz", "secret"})
        writeFile(web / name, name);
    writeFile(web / "importer.wasm", fileBytes);
    fs::create_directory(web / "nested");
    writeFile(web / "nested" / "app.js", "nested");

    const auto index = requestReply(server, server.start("GET", "/") + "\r\n");
    CHECK(index.status == 200);
    CHECK(index.body == "index.html");
    CHECK(index.header("Cache-Control") == "no-store");
    CHECK(index.header("Access-Control-Allow-Origin").empty());
    for (const auto* name : {"index.html", "app.js", "style.css", "logo.png", "importer.js", "worker.js", "decoder.js", "decoder.wasm.gz"}) {
        const auto reply = requestReply(server, server.start("GET", std::string("/") + name) + "\r\n");
        CHECK(reply.status == 200);
        CHECK(reply.body == name);
        if (std::string_view(name) == "decoder.wasm.gz") {
            // The page unpacks this itself, so the browser must not.
            CHECK(reply.header("Content-Type") == "application/gzip");
            CHECK(reply.header("Content-Encoding").empty());
        }
        const auto file = std::string_view(name);
        if (file == "importer.js" || file == "worker.js" || file == "decoder.js" || file == "decoder.wasm.gz") {
            CHECK(reply.header("Cache-Control") == "private, no-cache");
            CHECK_FALSE(reply.header("ETag").empty());
        }
    }
    for (const auto* path : {"/secret", "/nested/app.js", "/../app.js", "/%61pp.js", "/app.js/"})
        checkError(requestReply(server, server.start("GET", path) + "\r\n"), 404);

    const auto start = server.start("GET", "/importer.wasm?v=19");
    const auto initial = requestReply(server, start + "If-None-Match: *\r\n\r\n");
    CHECK(initial.status == 304);
    REQUIRE_FALSE(initial.header("ETag").empty());
    const auto asset = requestReply(server, start + "If-None-Match: \"stale\"\r\n\r\n");
    CHECK(asset.status == 200);
    CHECK(asset.body == fileBytes);
    CHECK(asset.header("Content-Type") == "application/wasm");
    CHECK(asset.header("Cache-Control") == "private, no-cache");
    CHECK(asset.header("ETag") == initial.header("ETag"));
    const auto cached = requestReply(server, start + "If-None-Match: \"stale\", " + asset.header("ETag") + "\r\n\r\n");
    CHECK(cached.status == 304);
    CHECK(cached.body.empty());
    CHECK(cached.header("Content-Length").empty());
    CHECK(cached.header("ETag") == asset.header("ETag"));
}

TEST_CASE("Wireless delivers complete browser assets across overlapping requests and a disconnect")
{
    Server server;
    const auto web = server.sandbox.path / "web";
    const std::string page(7480, 'p');
    writeFile(web / "index.html", page);
    writeFile(web / "app.js", fileBytes);
    Socket script;
    {
        Socket document;
        server.connectClient(document);
        sendAll(document, server.start("GET", "/") + "\r\n");
        {
            Socket abandoned;
            server.connectClient(abandoned);
            sendAll(abandoned, server.start("GET", "/app.js") + "\r\n");
        }
        server.connectClient(script);
        sendAll(script, server.start("GET", "/app.js") + "\r\n");
        CHECK(readReply(document).body == page);
    }
    CHECK(readReply(script).body == fileBytes);
}

TEST_CASE("Wireless pairs with a raw code and limits guesses across connections")
{
    Server server;
    checkError(post(server, "/api/pair", plain, "1234"), 400);
    const auto origin = "Origin: http://" + server.host + "\r\n";
    const auto paired = post(server, "/api/pair", plain + origin, code);
    CHECK(paired.status == 200);
    CHECK(paired.body == std::string("{\"token\":\"") + token + "\"}");
    CHECK(paired.header("Cache-Control") == "no-store");
    CHECK(paired.header("Access-Control-Allow-Origin").empty());

    for (int i = 0; i < 4; ++i)
        checkError(post(server, "/api/pair", plain, "654321"), 401);
    const auto limited = post(server, "/api/pair", plain, code);
    checkError(limited, 429);
    CHECK(limited.header("Retry-After") == "30");
}

TEST_CASE("Wireless authenticates APIs and dispatches the raw target and text body")
{
    Server server;
    writeFile(server.sandbox.path / "art.png", fileBytes);
    const auto get = server.start("GET", "/api/library");
    checkError(requestReply(server, get + "\r\n"), 401);
    checkError(requestReply(server, get + "Authorization: Bearer wrong\r\n\r\n"), 401);
    const auto reply = requestReply(server, get + auth + "\r\n");
    CHECK(reply.status == 200);
    CHECK(reply.body == library);
    const auto art = requestReply(server, server.start("GET", "/api/art?song=A%26B") + auth + "\r\n");
    CHECK(art.status == 200);
    CHECK(art.header("Content-Type") == "image/png");
    CHECK(art.body == fileBytes);
    const auto deleted = post(server, "/api/delete", auth + plain, form);
    CHECK(deleted.status == 200);
    CHECK(deleted.body == R"({"ok":true})");
    checkError(post(server, "/api/delete", auth + binary, form), 415);
    checkError(requestReply(server, server.start("OPTIONS", "/api/library") + auth + "\r\n"), 405);
}

TEST_CASE("Wireless rejects foreign origins and ambiguous request framing")
{
    Server server;
    const auto get = server.start("GET", "/api/library");
    const auto request = server.start("POST", "/api/delete") + auth + plain;
    checkError(requestReply(server, "GET / HTTP/1.1\r\n\r\n"), 400);
    checkError(requestReply(server, "GET / HTTP/1.1\r\nHost: wrong.example\r\n\r\n"), 400);
    checkError(requestReply(server, "GET / HTTP/1.0\r\nHost: " + server.host + "\r\n\r\n"), 400);
    checkError(requestReply(server, server.start("GET", "http://" + server.host + "/") + "\r\n"), 400);
    checkError(requestReply(server, get + "Host: " + server.host + "\r\n\r\n"), 400);
    checkError(requestReply(server, get + auth + "Origin: null\r\n\r\n"), 403);
    checkError(requestReply(server, get + auth + "Origin: https://" + server.host + "\r\n\r\n"), 403);
    checkError(requestReply(server, get + auth + "Origin: http://" + server.host + ".evil\r\n\r\n"), 403);
    checkError(requestReply(server, get + auth + auth + "\r\n"), 400);
    checkError(requestReply(server, get + auth + " Content-Length: 0\r\n\r\n"), 400);
    checkError(requestReply(server, get + auth + "Content-Length : 0\r\n\r\n"), 400);
    checkError(requestReply(server, get + auth + "Content-Length: 1\r\n\r\nx"), 400);
    checkError(requestReply(server, request + "\r\n"), 411);
    checkError(requestReply(server, request + "Content-Length: 0\r\nContent-Length: 0\r\n\r\n"), 400);
    checkError(requestReply(server, request + "Content-Length: 0, 0\r\n\r\n"), 400);
    checkError(requestReply(server, request + "Content-Length: 18446744073709551616\r\n\r\n"), 400);
    checkError(requestReply(server, request + "Content-Length: 0\r\nTransfer-Encoding: chunked\r\n\r\n"), 400);
    checkError(requestReply(server, request + "Content-Length: 0\r\nExpect: 100-continue\r\n\r\n"), 417);
    checkError(requestReply(server, request + "Content-Length: 8193\r\n\r\n"), 413);
    checkError(requestReply(server, get + "X-Test: " + std::string(8200, 'a') + "\r\n\r\n"), 431);
    checkError(requestReply(server, server.start("GET", "/" + std::string(4096, 'a')) + "\r\n"), 414);
}

TEST_CASE("Wireless streams binary uploads and preserves library errors")
{
    Server server;
    const auto staging = server.sandbox.path / ".wireless";
    const auto request = server.start("POST", installTarget);
    {
        Socket unauthorized;
        server.connectClient(unauthorized);
        sendAll(unauthorized, request + binary + "Content-Length: 100\r\n\r\n");
        checkError(readReply(unauthorized), 401);
    }
    checkError(requestReply(server, request + auth + binary + "Content-Length: 540057613\r\n\r\n"), 413);
    checkError(post(server, installTarget, auth + plain, "PK"), 415);

    const auto truncated = requestReply(server, request + auth + binary + "Content-Length: 100\r\n\r\nCCS1");
    checkError(truncated, 400);

    Socket client;
    server.connectClient(client);
    const auto header = request + auth + binary + "Content-Length: " + std::to_string(streamBytes.size());
    sendAll(client, header + "\r\n\r");
    std::this_thread::sleep_for(10ms);
    sendAll(client, "\n" + streamBytes);
    const auto installed = readReply(client);
    CHECK(installed.status == 200);
    CHECK(installed.body == R"({"ok":true})");

    checkError(post(server, "/api/install?name=duplicate.osz", auth + binary, streamBytes), 409);
    CHECK_FALSE(fs::exists(staging));
}

TEST_CASE("Wireless times out incomplete headers and stops an in-progress upload")
{
    Server server;
    {
        Socket slow;
        server.connectClient(slow);
        sendAll(slow, "GET / HTTP/1.1\r\n");
        checkError(readReply(slow), 408);
    }

    installStarted.store(false);
    Socket upload;
    server.connectClient(upload);
    sendAll(upload, server.start("POST", installTarget) + auth + binary + "Content-Length: 100\r\n\r\nCCS1");
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (!installStarted.load() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(10ms);
    REQUIRE(installStarted.load());
    const auto beforeStop = std::chrono::steady_clock::now();
    server.finish();
    CHECK(std::chrono::steady_clock::now() - beforeStop < 1s);
    CHECK(server.result);
    CHECK(fcntl(server.listener.fd, F_GETFL) == server.originalFlags);
    CHECK_FALSE(fs::exists(server.sandbox.path / ".wireless"));
}

TEST_CASE("Wireless reports pairing and each upload's progress and result")
{
    using Result = wireless::Status::Result;
    Server server;
    checkError(post(server, "/api/pair", plain, "654321"), 401);
    CHECK_FALSE(server.shown().paired);
    CHECK(post(server, "/api/pair", plain, code).status == 200);
    CHECK(server.shown().paired);
    CHECK_FALSE(server.shown().receiving);
    CHECK(server.shown().last == Result::None);

    {
        Socket client;
        server.connectClient(client);
        const auto header = server.start("POST", installTarget) + auth + binary
            + "Content-Length: " + std::to_string(streamBytes.size()) + "\r\n\r\n";
        sendAll(client, header + streamBytes.substr(0, 1000));
        REQUIRE(server.waitForReceived(1000));
        CHECK(server.shown().name == "My Song");
        CHECK(server.shown().total == streamBytes.size());
        sendAll(client, std::string_view(streamBytes).substr(1000));
        CHECK(readReply(client).status == 200);
    }
    auto shown = server.shown();
    CHECK_FALSE(shown.receiving);
    CHECK(shown.received == streamBytes.size());
    CHECK(shown.added == 1);
    CHECK(shown.last == Result::Added);
    CHECK(shown.lastName == "My Song");

    post(server, "/api/install?name=duplicate.osz", auth + binary, streamBytes);
    CHECK(server.shown().last == Result::Duplicate);
    CHECK(server.shown().lastName == "duplicate");

    post(server, "/api/install?name=%E6%AD%8C.OSZ", auth + binary, "CCS1 damaged");
    CHECK(server.shown().last == Result::Failed);
    CHECK(server.shown().lastName == "\xE6\xAD\x8C");

    post(server, "/api/install?name=Night%20Rail.osk", auth + binary, "CCS1 damaged");
    CHECK(server.shown().lastName == "Night Rail");

    // The browser goes away halfway through.
    checkError(requestReply(server, server.start("POST", installTarget) + auth + binary
        + "Content-Length: 100\r\n\r\nCCS1"), 400);
    shown = server.shown();
    CHECK_FALSE(shown.receiving);
    CHECK(shown.last == Result::Failed);
    CHECK(shown.added == 1);
}

TEST_CASE("Wireless does not count an upload cut off by stopping")
{
    Server server;
    Socket upload;
    server.connectClient(upload);
    sendAll(upload, server.start("POST", installTarget) + auth + binary + "Content-Length: 100\r\n\r\nCCS1");
    REQUIRE(server.waitForReceived(4));
    server.finish();
    const auto shown = server.shown();
    CHECK_FALSE(shown.receiving);
    CHECK(shown.added == 0);
    CHECK(shown.last == wireless::Status::Result::None);
}
