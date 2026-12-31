#include "Proxy.h"

#include <ws2tcpip.h>
#include <windows.h>
#include <array>
#include <cstring>
#include <string>
#include <string_view>

#include "Net.h"

namespace
{
constexpr size_t MaxHeader = size_t{64} * 1024;
constexpr int MaxConnections = 400;
constexpr ULONGLONG HeaderTimeoutMs = ULONGLONG{30} * 1000;
constexpr ULONGLONG IdleTimeoutMs = ULONGLONG{60} * 60 * 1000;

std::atomic<int> g_connections{0};

struct Request
{
    std::string method, host, port;
    std::string forward; // What to send to the server right after connecting.
};

bool SameText(std::string_view a, std::string_view b)
{
    // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage): the length is passed.
    return a.size() == b.size() && _strnicmp(a.data(), b.data(), a.size()) == 0;
}

bool SplitAuthority(std::string_view authority, const char* defaultPort, Request& out)
{
    if (const size_t at = authority.rfind('@'); at != std::string_view::npos) authority.remove_prefix(at + 1);
    std::string_view port = defaultPort;
    size_t hostEnd = authority.size();
    const size_t bracket = authority.find(']'); // [IPv6 address]
    const size_t colon = authority.find(':', bracket == std::string_view::npos ? 0 : bracket);
    if (colon != std::string_view::npos)
    {
        port = authority.substr(colon + 1);
        hostEnd = colon;
    }
    std::string_view host = authority.substr(0, hostEnd);
    if (host.size() > 2 && host.front() == '[' && host.back() == ']') host = host.substr(1, host.size() - 2);
    if (host.empty() || port.empty() || port.find_first_not_of("0123456789") != std::string_view::npos) return false;
    out.host = host;
    out.port = port;
    return true;
}

// header ends with an empty line.
bool ParseRequest(std::string_view header, Request& out)
{
    const std::string_view line = header.substr(0, header.find("\r\n"));
    const size_t first = line.find(' '), last = line.rfind(' ');
    if (first == std::string_view::npos || last <= first) return false;
    const std::string_view target = line.substr(first + 1, last - first - 1);
    out.method = line.substr(0, first);
    if (out.method == "CONNECT") return SplitAuthority(target, "443", out);

    constexpr std::string_view Scheme = "http://";
    if (target.size() <= Scheme.size() || !SameText(target.substr(0, Scheme.size()), Scheme)) return false;
    const std::string_view rest = target.substr(Scheme.size());
    const size_t pathStart = rest.find_first_of("/?");
    if (!SplitAuthority(rest.substr(0, pathStart), "80", out)) return false;
    std::string path(pathStart == std::string_view::npos ? "/" : rest.substr(pathStart));
    if (path[0] == '?') path.insert(0, "/");

    // One connection, one request: the next one may be for another server.
    out.forward = out.method + " " + path + std::string(line.substr(last)) + "\r\nConnection: close\r\n";
    for (size_t pos = line.size() + 2; pos < header.size();)
    {
        const size_t end = header.find("\r\n", pos);
        if (end == std::string_view::npos || end == pos) break;
        const std::string_view field = header.substr(pos, end - pos);
        const std::string_view name = field.substr(0, field.find(':'));
        if (!SameText(name, "Connection") && !SameText(name, "Proxy-Connection") && !SameText(name, "Keep-Alive")
            && !SameText(name, "Proxy-Authorization"))
            out.forward.append(field).append("\r\n");
        pos = end + 2;
    }
    out.forward += "\r\n";
    return true;
}

// The proxy must not give access to programs on this computer itself.
bool IsThisComputer(SOCKET s)
{
    sockaddr_storage local{}, peer{};
    int localSize = sizeof(local), peerSize = sizeof(peer);
    if (getsockname(s, reinterpret_cast<sockaddr*>(&local), &localSize) != 0
        || getpeername(s, reinterpret_cast<sockaddr*>(&peer), &peerSize) != 0)
        return true;
    if (local.ss_family == AF_INET)
        return reinterpret_cast<sockaddr_in&>(local).sin_addr.s_addr == reinterpret_cast<sockaddr_in&>(peer).sin_addr.s_addr;
    return std::memcmp(&reinterpret_cast<sockaddr_in6&>(local).sin6_addr, &reinterpret_cast<sockaddr_in6&>(peer).sin6_addr,
                       sizeof(in6_addr))
        == 0;
}

SOCKET ConnectTo(const Request& request, const std::atomic<bool>& stop)
{
    addrinfo hints{}, *found = nullptr;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_ADDRCONFIG;
    if (getaddrinfo(request.host.c_str(), request.port.c_str(), &hints, &found) != 0) return INVALID_SOCKET;
    SOCKET s = INVALID_SOCKET;
    for (const auto* a = found; a && s == INVALID_SOCKET && !stop; a = a->ai_next)
    {
        s = ConnectWithTimeout(a->ai_addr, static_cast<int>(a->ai_addrlen), 5000, stop);
        if (s != INVALID_SOCKET && IsThisComputer(s))
        {
            closesocket(s);
            s = INVALID_SOCKET;
        }
    }
    freeaddrinfo(found);
    return s;
}

// Copies data in one direction until from closes.
void Pump(SOCKET from, SOCKET to, const std::atomic<bool>& stop)
{
    std::array<char, size_t{32} * 1024> buf;
    ULONGLONG lastData = GetTickCount64();
    while (!stop && GetTickCount64() - lastData < IdleTimeoutMs)
    {
        if (!WaitReadable(from, 500)) continue;
        const int n = recv(from, buf.data(), static_cast<int>(buf.size()), 0);
        if (n < 0 || (n > 0 && !SendAll(to, buf.data(), static_cast<size_t>(n))))
        {
            // Connection lost: the other direction must end too.
            shutdown(from, SD_BOTH);
            shutdown(to, SD_BOTH);
            return;
        }
        if (n == 0) break;
        lastData = GetTickCount64();
    }
    shutdown(to, SD_SEND);
}

void Serve(SOCKET client, const std::atomic<bool>& stop)
{
    const auto reply = [client](std::string_view text) { SendAll(client, text.data(), text.size()); };

    std::string received;
    size_t headerEnd = std::string::npos;
    const ULONGLONG started = GetTickCount64();
    while (headerEnd == std::string::npos)
    {
        if (stop || received.size() > MaxHeader || GetTickCount64() - started > HeaderTimeoutMs) return;
        if (!WaitReadable(client, 500)) continue;
        char buf[4096];
        const int n = recv(client, buf, sizeof(buf), 0);
        if (n <= 0) return;
        received.append(buf, static_cast<size_t>(n));
        headerEnd = received.find("\r\n\r\n");
    }
    headerEnd += 4;

    Request request;
    if (!ParseRequest(std::string_view(received).substr(0, headerEnd), request))
        return reply("HTTP/1.1 400 Bad Request\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");
    const SOCKET server = ConnectTo(request, stop);
    if (server == INVALID_SOCKET) return reply("HTTP/1.1 502 Bad Gateway\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");

    const BOOL noDelay = TRUE;
    setsockopt(server, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay));
    setsockopt(client, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay));

    if (request.method == "CONNECT") reply("HTTP/1.1 200 Connection Established\r\n\r\n");
    request.forward.append(received, headerEnd, std::string::npos);
    if (SendAll(server, request.forward.data(), request.forward.size()))
    {
        std::thread upload([&] { Pump(client, server, stop); });
        Pump(server, client, stop);
        upload.join();
    }
    closesocket(server);
}
}

Proxy::~Proxy()
{
    *m_stop = true;
    StopListening();
}

void Proxy::StopListening()
{
    if (!m_thread.joinable()) return;
    m_stopListening = true;
    m_thread.join();
}

bool Proxy::Start(in_addr address)
{
    StopListening();
    m_stopListening = false;

    const SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(Port);
    addr.sin_addr = address;
    if (bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || listen(listener, SOMAXCONN) != 0)
    {
        closesocket(listener);
        return false;
    }

    m_thread = std::thread(
        [this, listener]
        {
            while (!m_stopListening)
            {
                if (!WaitReadable(listener, 200)) continue;
                const SOCKET client = accept(listener, nullptr, nullptr);
                if (client == INVALID_SOCKET) continue;
                if (g_connections >= MaxConnections)
                {
                    closesocket(client);
                    continue;
                }
                ++g_connections;
                // The thread ends by itself after m_stop: it cannot be waited for, because a server name lookup cannot be interrupted.
                std::thread(
                    [client, stop = m_stop]
                    {
                        Serve(client, *stop);
                        closesocket(client);
                        --g_connections;
                    })
                    .detach();
            }
            closesocket(listener);
        });
    return true;
}
