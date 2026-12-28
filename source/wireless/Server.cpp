#include "wireless/Server.hpp"
#include "wireless/Library.hpp"
#include "wireless/Status.hpp"
#include "storage/Files.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string_view>
#include <vector>

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

namespace wireless {
namespace {

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
using Time = Clock::time_point;
using files::File;

constexpr std::size_t bufferSize = 32 * 1024;
constexpr std::size_t headerLimit = 8192;
constexpr std::size_t sendSize = 8192;
constexpr std::size_t textLimit = 8192;
constexpr std::size_t targetLimit = 4096;
constexpr std::uint64_t uploadLimit = (512ULL << 20) + 12 + 4096ULL * (10 + 768);
constexpr auto ioIdle = 5s;

bool retryable(int error)
{
    return error == EINTR || error == EAGAIN || error == EWOULDBLOCK;
}

short waitFor(int fd, short event, Time deadline, const std::atomic<bool>& stop)
{
    while (!stop.load()) {
        const auto now = Clock::now();
        if (now >= deadline) {
            errno = ETIMEDOUT;
            return 0;
        }
        const auto wait = std::min(100ms, std::chrono::ceil<std::chrono::milliseconds>(deadline - now));
        pollfd socket{fd, event, 0};
        const int result = poll(&socket, 1, static_cast<int>(wait.count()));
        if (result > 0)
            return socket.revents;
        if (result < 0 && !retryable(errno))
            return 0;
    }
    errno = ECANCELED;
    return 0;
}

struct Connection {
    int fd;
    const std::atomic<bool>& stop;

    ~Connection() { close(fd); }

    void finish(std::vector<char>& buffer) const
    {
        // On hardware, closing immediately after SHUT_WR can reset queued TCP data.
        // Wait for the peer's FIN, but don't let a stalled client hold the listener.
        if (shutdown(fd, SHUT_WR) != 0)
            return;
        const auto deadline = Clock::now() + 2s;
        while (read(buffer.data(), buffer.size(), deadline) > 0) {}
    }

    bool configure() const
    {
#if defined(SO_NOSIGPIPE) && !defined(MSG_NOSIGNAL) && !defined(__3DS__)
        const int enabled = 1;
        if (setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled)) != 0)
            return false;
#endif
        return fcntl(fd, F_SETFL, O_NONBLOCK) == 0;
    }

    ssize_t read(char* data, std::size_t size, Time deadline) const
    {
        // Uploads usually have data queued already. Waiting before every read made
        // them several times slower, so wait only when there is nothing to read.
        while (!stop.load() && Clock::now() < deadline) {
            const auto count = recv(fd, data, size, 0);
            if (count >= 0 || !retryable(errno))
                return count;
            if (!waitFor(fd, POLLIN, deadline, stop))
                return -1;
        }
        errno = stop.load() ? ECANCELED : ETIMEDOUT;
        return -1;
    }

    bool write(std::string_view data, Time deadline) const
    {
#if defined(MSG_NOSIGNAL) && !defined(__3DS__)
        constexpr int flags = MSG_NOSIGNAL;
#else
        constexpr int flags = 0;
#endif
        auto idle = Clock::now() + ioIdle;
        while (!data.empty()) {
            if (!waitFor(fd, POLLOUT, std::min(deadline, idle), stop))
                return false;
            const auto count = send(fd, data.data(), std::min(data.size(), sendSize), flags);
            if (count < 0 && retryable(errno))
                continue;
            if (count <= 0)
                return false;
            data.remove_prefix(static_cast<std::size_t>(count));
            idle = Clock::now() + ioIdle;
        }
        return true;
    }
};

char lower(char ch)
{
    return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch + ('a' - 'A')) : ch;
}

bool equalsIgnoreCase(std::string_view left, std::string_view right)
{
    return left.size() == right.size() && std::equal(left.begin(), left.end(), right.begin(),
        [](char a, char b) { return lower(a) == lower(b); });
}

std::string_view trim(std::string_view value)
{
    const auto start = value.find_first_not_of(" \t");
    if (start == std::string_view::npos)
        return {};
    return value.substr(start, value.find_last_not_of(" \t") - start + 1);
}

bool digit(char ch)
{
    return ch >= '0' && ch <= '9';
}

bool hexDigit(char ch)
{
    return digit(ch) || (lower(ch) >= 'a' && lower(ch) <= 'f');
}

bool tokenChar(char ch)
{
    return digit(ch) || (lower(ch) >= 'a' && lower(ch) <= 'z')
        || std::string_view("!#$%&'*+-.^_`|~").find(ch) != std::string_view::npos;
}

bool requestTarget(std::string_view target)
{
    if (target.empty() || target.front() != '/' || target.substr(0, 2) == "//")
        return false;
    for (std::size_t i = 0; i < target.size(); ++i) {
        const char ch = target[i];
        if (digit(ch) || (lower(ch) >= 'a' && lower(ch) <= 'z')
            || std::string_view("/?:@!$&'()*+,;=-._~").find(ch) != std::string_view::npos)
            continue;
        if (ch != '%' || i + 2 >= target.size() || !hexDigit(target[i + 1]) || !hexDigit(target[i + 2]))
            return false;
        i += 2;
    }
    return true;
}

struct Request {
    std::string method;
    std::string target;
    std::uint64_t length = 0;
    bool hasLength = false;
    std::string_view authorization;
    std::string_view type;
    std::string ifNoneMatch;
};

int parseRequest(std::string_view headers, const std::string& host, const std::string& origin,
                 Request& request)
{
    const auto lineEnd = headers.find("\r\n");
    const auto line = headers.substr(0, lineEnd);
    const auto firstSpace = line.find(' ');
    const auto lastSpace = line.rfind(' ');
    if (firstSpace == 0 || firstSpace == lastSpace || line.substr(lastSpace + 1) != "HTTP/1.1")
        return 400;
    const auto method = line.substr(0, firstSpace);
    const auto target = line.substr(firstSpace + 1, lastSpace - firstSpace - 1);
    if (target.size() > targetLimit)
        return 414;
    if (!std::all_of(method.begin(), method.end(), tokenChar) || !requestTarget(target))
        return 400;
    request.method = method;
    request.target = target;

    enum Field { Host, Origin, Authorization, Length, Type, Validator, FieldCount };
    constexpr std::array<std::string_view, FieldCount> names{
        "host", "origin", "authorization", "content-length", "content-type", "if-none-match"
    };
    std::array<bool, FieldCount> seen{};
    std::array<std::string_view, FieldCount> values{};
    headers.remove_prefix(lineEnd == std::string_view::npos ? headers.size() : lineEnd + 2);
    while (!headers.empty()) {
        const auto end = headers.find("\r\n");
        const auto field = headers.substr(0, end);
        headers.remove_prefix(end == std::string_view::npos ? headers.size() : end + 2);
        const auto colon = field.find(':');
        const auto name = field.substr(0, colon);
        if (colon == std::string_view::npos || name.empty()
            || !std::all_of(name.begin(), name.end(), tokenChar))
            return 400;
        const auto value = trim(field.substr(colon + 1));
        for (unsigned char ch : value)
            if ((ch < ' ' && ch != '\t') || ch == 127)
                return 400;
        if (equalsIgnoreCase(name, "transfer-encoding") || equalsIgnoreCase(name, "trailer"))
            return 400;
        if (equalsIgnoreCase(name, "expect"))
            return 417;
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (!equalsIgnoreCase(name, names[i]))
                continue;
            if (seen[i])
                return 400;
            seen[i] = true;
            values[i] = value;
            break;
        }
    }
    if (!seen[Host] || values[Host] != host)
        return 400;
    if (seen[Origin] && values[Origin] != origin)
        return 403;

    if (seen[Length]) {
        if (values[Length].empty())
            return 400;
        for (char ch : values[Length]) {
            if (!digit(ch))
                return 400;
            const unsigned n = ch - '0';
            if (request.length > (std::numeric_limits<std::uint64_t>::max() - n) / 10)
                return 400;
            request.length = request.length * 10 + n;
        }
    }
    request.hasLength = seen[Length];
    request.authorization = values[Authorization];
    request.type = values[Type];
    request.ifNoneMatch = values[Validator];
    return 0;
}

int receiveHeaders(const Connection& socket, std::vector<char>& buffer, std::string_view& headers,
                   std::string_view& prefix)
{
    const auto deadline = Clock::now() + 2s;
    std::size_t used = 0;
    while (used < headerLimit) {
        const auto count = socket.read(buffer.data() + used, headerLimit - used, deadline);
        if (count <= 0)
            return count < 0 && errno == ETIMEDOUT ? 408 : 400;
        const auto received = std::string_view(buffer.data(), used + count);
        const auto end = received.find("\r\n\r\n", used > 3 ? used - 3 : 0);
        if (end != std::string_view::npos) {
            headers = received.substr(0, end);
            prefix = received.substr(end + 4);
            return 0;
        }
        used = received.size();
    }
    return 431;
}

template<class Sink>
int receiveBody(const Connection& socket, std::vector<char>& buffer, std::string_view prefix,
                std::uint64_t length, Time deadline, const Sink& sink)
{
    prefix = prefix.substr(0, static_cast<std::size_t>(std::min<std::uint64_t>(length, prefix.size())));
    if (!prefix.empty() && !sink(prefix))
        return 507;
    length -= prefix.size();
    while (length > 0) {
        const auto size = static_cast<std::size_t>(std::min<std::uint64_t>(length, buffer.size()));
        const auto count = socket.read(buffer.data(), size, std::min(deadline, Clock::now() + ioIdle));
        if (count <= 0)
            return count < 0 && errno == ETIMEDOUT ? 408 : 400;
        if (!sink(std::string_view(buffer.data(), static_cast<std::size_t>(count))))
            return 507;
        length -= static_cast<std::size_t>(count);
    }
    return 0;
}

bool matchesSecret(std::string_view candidate, std::string_view secret)
{
    if (candidate.size() != secret.size())
        return false;
    volatile unsigned difference = 0;
    for (std::size_t i = 0; i < secret.size(); ++i)
        difference |= static_cast<unsigned char>(candidate[i]) ^ static_cast<unsigned char>(secret[i]);
    return difference == 0;
}

bool plainText(std::string_view type)
{
    const auto separator = type.find(';');
    if (!equalsIgnoreCase(trim(type.substr(0, separator)), "text/plain"))
        return false;
    if (separator == std::string_view::npos)
        return true;
    const auto parameter = trim(type.substr(separator + 1));
    const auto equals = parameter.find('=');
    if (equals == std::string_view::npos || !equalsIgnoreCase(trim(parameter.substr(0, equals)), "charset"))
        return false;
    const auto value = trim(parameter.substr(equals + 1));
    return equalsIgnoreCase(value, "utf-8") || equalsIgnoreCase(value, "\"utf-8\"");
}

struct PairLimit {
    std::array<Time, 5> attempts{};
    std::size_t next = 0;
    std::size_t count = 0;

    bool allow()
    {
        const auto now = Clock::now();
        if (count == attempts.size() && now - attempts[next] < 30s)
            return false;
        attempts[next] = now;
        next = (next + 1) % attempts.size();
        count = std::min(count + 1, attempts.size());
        return true;
    }
};

const char* reason(int status)
{
    switch (status) {
    case 200: return "OK";
    case 201: return "Created";
    case 204: return "No Content";
    case 304: return "Not Modified";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 408: return "Request Timeout";
    case 409: return "Conflict";
    case 411: return "Length Required";
    case 413: return "Content Too Large";
    case 414: return "URI Too Long";
    case 415: return "Unsupported Media Type";
    case 417: return "Expectation Failed";
    case 422: return "Unprocessable Content";
    case 429: return "Too Many Requests";
    case 431: return "Request Header Fields Too Large";
    case 500: return "Internal Server Error";
    case 503: return "Service Unavailable";
    case 507: return "Insufficient Storage";
    default: return "";
    }
}

std::string jsonString(std::string_view value)
{
    constexpr char hex[] = "0123456789abcdef";
    std::string quoted = "\"";
    for (unsigned char ch : value) {
        if (ch < ' ') {
            quoted += "\\u00";
            quoted += hex[ch >> 4];
            quoted += hex[ch & 15];
        } else {
            if (ch == '"' || ch == '\\')
                quoted += '\\';
            quoted += static_cast<char>(ch);
        }
    }
    return quoted + '"';
}

bool sendHeaders(const Connection& socket, Time deadline, int status, std::string_view type,
                 std::uint64_t length, std::string_view extra = {}, std::string_view etag = {})
{
    std::string headers = "HTTP/1.1 " + std::to_string(status) + ' ' + reason(status)
        + "\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\n";
    if (etag.empty()) {
        headers += "Cache-Control: no-store\r\n";
    } else {
        headers += "Cache-Control: private, no-cache\r\nETag: ";
        headers += etag;
        headers += "\r\n";
    }
    if (status != 204 && status != 304) {
        headers += "Content-Type: ";
        headers += type;
        headers += "\r\nContent-Length: " + std::to_string(length) + "\r\n";
    }
    headers += extra;
    headers += "\r\n";
    return socket.write(headers, deadline);
}

void sendBody(const Connection& socket, int status, std::string_view type, std::string_view body,
              std::string_view extra = {})
{
    const auto deadline = Clock::now() + 30s;
    if (sendHeaders(socket, deadline, status, type, body.size(), extra) && status != 204 && status != 304)
        socket.write(body, deadline);
}

void sendError(const Connection& socket, int status, std::string_view extra = {})
{
    if (status == 401 && extra.empty())
        extra = "WWW-Authenticate: Bearer\r\n";
    if (status == 429)
        extra = "Retry-After: 30\r\n";
    const auto message = std::string("{\"error\":") + jsonString(reason(status)) + '}';
    sendBody(socket, status, "application/json", message, extra);
}

bool etagMatches(std::string_view supplied, std::string_view etag)
{
    supplied = trim(supplied);
    if (supplied == "*")
        return true;
    while (!supplied.empty()) {
        if (supplied.substr(0, 2) == "W/")
            supplied.remove_prefix(2);
        if (supplied.empty() || supplied.front() != '"')
            return false;
        const auto end = supplied.find('"', 1);
        if (end == std::string_view::npos)
            return false;
        const auto candidate = supplied.substr(0, end + 1);
        supplied = trim(supplied.substr(end + 1));
        if (!supplied.empty() && supplied.front() != ',')
            return false;
        if (candidate == etag.substr(2))
            return true;
        if (!supplied.empty())
            supplied = trim(supplied.substr(1));
    }
    return false;
}

bool computeEtag(std::FILE* file, std::vector<char>& buffer, const std::atomic<bool>& stop,
                 std::string& etag)
{
    // RomFS contents are immutable for the life of this server, including when file mtimes are zero.
    std::uint64_t hash = 14695981039346656037ULL;
    while (!stop.load()) {
        const auto count = std::fread(buffer.data(), 1, buffer.size(), file);
        for (std::size_t i = 0; i < count; ++i) {
            hash ^= static_cast<unsigned char>(buffer[i]);
            hash *= 1099511628211ULL;
        }
        if (count < buffer.size())
            break;
    }
    if (stop.load() || std::ferror(file) || std::fseek(file, 0, SEEK_SET) != 0)
        return false;
    char encoded[32];
    std::snprintf(encoded, sizeof(encoded), "W/\"%016llx\"", static_cast<unsigned long long>(hash));
    etag = encoded;
    return true;
}

void sendFile(const Connection& socket, std::vector<char>& buffer, int status, const std::string& path,
              std::string_view type, std::string* etag = nullptr, std::string_view validator = {})
{
    struct stat info{};
    if (stat(path.c_str(), &info) != 0 || !S_ISREG(info.st_mode) || info.st_size < 0) {
        sendError(socket, 404);
        return;
    }
    File file(std::fopen(path.c_str(), "rb"));
    if (!file) {
        sendError(socket, 404);
        return;
    }

    const auto deadline = Clock::now() + 30s;
    auto length = static_cast<std::uint64_t>(info.st_size);
    if (etag) {
        if (etag->empty() && !computeEtag(file.get(), buffer, socket.stop, *etag)) {
            sendError(socket, 500);
            return;
        }
        if (etagMatches(validator, *etag)) {
            sendHeaders(socket, deadline, 304, {}, 0, {}, *etag);
            return;
        }
    }
    if (!sendHeaders(socket, deadline, status, type, length, {}, etag ? *etag : std::string_view{}))
        return;
    while (length > 0 && !socket.stop.load() && Clock::now() < deadline) {
        const auto want = static_cast<std::size_t>(std::min<std::uint64_t>(length, buffer.size()));
        const auto read = std::fread(buffer.data(), 1, want, file.get());
        if (read == 0 || !socket.write(std::string_view(buffer.data(), read), deadline))
            return;
        length -= read;
    }
}

void sendResponse(const Connection& socket, std::vector<char>& buffer, const Response& response)
{
    if (response.type.empty() || response.type.find_first_of("\r\n") != std::string::npos) {
        sendError(socket, 500);
        return;
    }
    if (response.file.empty())
        sendBody(socket, response.status, response.type, response.body);
    else
        sendFile(socket, buffer, response.status, response.file, response.type);
}

// The song or skin folder an upload will create, as shown on the console.
std::string uploadName(std::string_view target)
{
    const auto start = target.find("?name=");
    if (start == std::string_view::npos)
        return {};
    target.remove_prefix(start + 6);
    target = target.substr(0, target.find('&'));
    auto value = [](char ch) { return digit(ch) ? ch - '0' : lower(ch) - 'a' + 10; };
    std::string name;
    for (std::size_t i = 0; i < target.size(); ++i) {
        if (target[i] == '%' && i + 2 < target.size()) {
            name += static_cast<char>(value(target[i + 1]) * 16 + value(target[i + 2]));
            i += 2;
        } else {
            name += target[i];
        }
    }
    const auto extension = std::string_view(name).substr(name.size() - std::min<std::size_t>(4, name.size()));
    if (name.size() > 4 && (equalsIgnoreCase(extension, ".osz") || equalsIgnoreCase(extension, ".osk")))
        name.resize(name.size() - 4);
    return name;
}

void install(const Connection& socket, std::vector<char>& buffer, std::string_view prefix,
             const std::string& root, const Request& request, std::atomic<bool>& stop, Status& status)
{
    auto remaining = request.length;
    auto pending = prefix.substr(0, static_cast<std::size_t>(std::min<std::uint64_t>(remaining, prefix.size())));
    const auto deadline = Clock::now() + 10min;
    int error = 0;
    status.begin(uploadName(request.target), request.length);
    status.receive(pending.size());
    const auto readExact = [&](void* destination, std::size_t size) {
        if (size > remaining || error || stop.load())
            return false;
        auto* output = static_cast<char*>(destination);
        while (size > 0) {
            if (pending.empty()) {
                const auto capacity = static_cast<std::size_t>(std::min<std::uint64_t>(remaining, buffer.size()));
                const auto count = socket.read(buffer.data(), capacity, std::min(deadline, Clock::now() + ioIdle));
                if (count <= 0) {
                    error = count < 0 && errno == ETIMEDOUT ? 408 : 400;
                    return false;
                }
                pending = std::string_view(buffer.data(), static_cast<std::size_t>(count));
                status.receive(pending.size());
            }
            const auto count = std::min(size, pending.size());
            std::memcpy(output, pending.data(), count);
            pending.remove_prefix(count);
            remaining -= count;
            output += count;
            size -= count;
        }
        return true;
    };

    const auto response = installStream(root, request.target, request.length, readExact, stop);
    if (stop.load() && response.status != 200) {
        status.cancel();
        return;
    }
    // Before replying, so the console is up to date when the browser hears the result.
    status.finish(error ? Status::Result::Failed :
                  response.status == 200 ? Status::Result::Added :
                  response.status == 409 ? Status::Result::Duplicate : Status::Result::Failed);
    if (stop.load())
        return;
    if (error)
        sendError(socket, error);
    else
        sendResponse(socket, buffer, response);
}

struct Asset {
    std::string_view name;
    std::string_view type;
};

constexpr std::array<Asset, 4> webAssets{{
    {"index.html", "text/html; charset=utf-8"},
    {"app.js", "text/javascript; charset=utf-8"},
    {"style.css", "text/css; charset=utf-8"},
    {"logo.png", "image/png"}
}};
constexpr std::array<Asset, 5> importerAssets{{
    {"decoder.js", "text/javascript; charset=utf-8"},
    {"decoder.wasm.gz", "application/gzip"},
    {"importer.js", "text/javascript; charset=utf-8"},
    {"importer.wasm", "application/wasm"},
    {"worker.js", "text/javascript; charset=utf-8"}
}};

struct Session {
    const std::string& host;
    const std::string origin;
    const std::string& code;
    const std::string& token;
    const std::string& root;
    const std::string webPrefix;
    practice::ChartIndex& charts;
    std::atomic<bool>& stop;
    Status& status;
    std::vector<char> buffer;
    PairLimit pairing;
    std::array<std::string, importerAssets.size()> etags;

    void staticFile(const Connection& socket, std::string_view path, std::string_view validator)
    {
        const auto name = path == "/" ? std::string_view("index.html") : path.substr(1);
        for (const auto& asset : webAssets) {
            if (name == asset.name) {
                sendFile(socket, buffer, 200, webPrefix + std::string(name), asset.type);
                return;
            }
        }
        for (std::size_t i = 0; i < importerAssets.size(); ++i) {
            if (name == importerAssets[i].name) {
                sendFile(socket, buffer, 200, webPrefix + std::string(name),
                         importerAssets[i].type, &etags[i], validator);
                return;
            }
        }
        sendError(socket, 404);
    }

    void request(const Connection& socket)
    {
        std::string_view headers;
        std::string_view prefix;
        Request request;
        int error = receiveHeaders(socket, buffer, headers, prefix);
        if (!error)
            error = parseRequest(headers, host, origin, request);
        if (error) {
            sendError(socket, error);
            return;
        }
        const auto path = std::string_view(request.target).substr(0, request.target.find('?'));
        if (path.substr(0, 5) != "/api/") {
            if (request.method != "GET")
                sendError(socket, 405, "Allow: GET\r\n");
            else if (request.length)
                sendError(socket, 400);
            else
                staticFile(socket, path, request.ifNoneMatch);
            return;
        }
        const bool pair = path == "/api/pair";
        const bool upload = path == "/api/install";
        if (!pair && (!equalsIgnoreCase(request.authorization.substr(0, 7), "Bearer ")
            || !matchesSecret(request.authorization.substr(7), token))) {
            sendError(socket, 401);
            return;
        }
        if (request.method == "GET" && !pair && !upload) {
            if (request.length)
                sendError(socket, 400);
            else if (!stop.load())
                sendResponse(socket, buffer, handle(root, request.method, request.target, {}, charts, stop));
            return;
        }
        if (request.method != "POST") {
            sendError(socket, 405, pair || upload ? "Allow: POST\r\n" : "Allow: GET, POST\r\n");
            return;
        }
        if (!request.hasLength) {
            sendError(socket, 411);
            return;
        }
        if (request.length > (upload ? uploadLimit : textLimit)) {
            sendError(socket, 413);
            return;
        }
        if (!(upload ? equalsIgnoreCase(request.type, "application/octet-stream") : plainText(request.type))) {
            sendError(socket, 415);
            return;
        }
        if (!request.length && (pair || upload)) {
            sendError(socket, 400);
            return;
        }
        if (upload) {
            install(socket, buffer, prefix, root, request, stop, status);
            return;
        }
        if (pair && request.length != 6) {
            sendError(socket, 400);
            return;
        }
        if (pair && !pairing.allow()) {
            sendError(socket, 429);
            return;
        }
        std::string body;
        body.reserve(static_cast<std::size_t>(request.length));
        error = receiveBody(socket, buffer, prefix, request.length, Clock::now() + ioIdle,
            [&](std::string_view chunk) {
                body.append(chunk);
                return true;
            });
        if (error) {
            sendError(socket, error);
            return;
        }
        if (stop.load())
            return;
        if (!pair) {
            sendResponse(socket, buffer, handle(root, request.method, request.target, body, charts, stop));
        } else if (!std::all_of(body.begin(), body.end(), digit)) {
            sendError(socket, 400);
        } else if (!matchesSecret(body, code)) {
            sendError(socket, 401);
        } else {
            status.pair();
            sendBody(socket, 200, "application/json", std::string("{\"token\":") + jsonString(token) + '}');
        }
    }
};

} // namespace

bool serve(int listeningSocket, const std::string& host, const std::string& code,
           const std::string& token, const std::string& root, const std::string& webRoot,
           std::atomic<bool>& stop, Status& status, practice::ChartIndex charts)
{
    if (host.empty() || token.empty() || webRoot.empty() || code.size() != 6
        || !std::all_of(code.begin(), code.end(), digit))
        return false;
    const int flags = fcntl(listeningSocket, F_GETFL);
    if (flags < 0 || fcntl(listeningSocket, F_SETFL, flags | O_NONBLOCK) != 0)
        return false;

    Session session{host, "http://" + host, code, token, root,
                    webRoot.back() == '/' ? webRoot : webRoot + '/', charts, stop, status,
                    std::vector<char>(bufferSize), {}, {}};
    while (!stop.load()) {
        const short events = waitFor(listeningSocket, POLLIN, Clock::now() + 100ms, stop);
        if (events & (POLLERR | POLLHUP | POLLNVAL))
            break;
        if (!events) {
            if (errno == ETIMEDOUT || errno == ECANCELED)
                continue;
            break;
        }
        if (!(events & POLLIN))
            continue;
        const int accepted = accept(listeningSocket, nullptr, nullptr);
        if (accepted < 0) {
            if (retryable(errno) || errno == ECONNABORTED)
                continue;
            break;
        }
        const Connection connection{accepted, stop};
        if (connection.configure()) {
            session.request(connection);
            connection.finish(session.buffer);
        }
    }
    return fcntl(listeningSocket, F_SETFL, flags) == 0 && stop.load();
}

} // namespace wireless
