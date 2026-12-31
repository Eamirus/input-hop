#include "ProxyRequest.h"

#include <cstring>

namespace
{
bool SameText(std::string_view a, std::string_view b)
{
    // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage): the length is passed.
    return a.size() == b.size() && _strnicmp(a.data(), b.data(), a.size()) == 0;
}

bool SplitAuthority(std::string_view authority, const char* defaultPort, ProxyRequest& out)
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
}

bool ParseProxyRequest(std::string_view header, ProxyRequest& out)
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
