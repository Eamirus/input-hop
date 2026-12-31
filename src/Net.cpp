#include "Net.h"

#include <windows.h>
#include <cstdint>

bool IsLocalNetwork(in_addr address)
{
    const uint32_t ip = ntohl(address.s_addr);
    return (ip >> 24) == 10 || (ip >> 24) == 127 || (ip >> 20) == 0xAC1 || (ip >> 16) == 0xC0A8 || (ip >> 16) == 0xA9FE;
}

bool SendAll(SOCKET s, const void* data, size_t size)
{
    const auto* p = static_cast<const char*>(data);
    while (size)
    {
        const int n = send(s, p, static_cast<int>(size), 0);
        if (n <= 0) return false;
        p += n;
        size -= static_cast<size_t>(n);
    }
    return true;
}

SOCKET ConnectWithTimeout(const sockaddr* addr, int size, ULONGLONG timeoutMs, const std::atomic<bool>& stop)
{
    const SOCKET s = socket(addr->sa_family, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return s;
    u_long nonBlocking = 1;
    ioctlsocket(s, FIONBIO, &nonBlocking);
    bool ok = connect(s, addr, size) == 0;
    if (!ok && WSAGetLastError() == WSAEWOULDBLOCK)
    {
        const ULONGLONG deadline = GetTickCount64() + timeoutMs;
        while (!stop && GetTickCount64() < deadline)
        {
            fd_set connected, failed;
            FD_ZERO(&connected);
            FD_SET(s, &connected);
            failed = connected;
            const timeval tv{0, 100 * 1000};
            if (select(0, nullptr, &connected, &failed, &tv) == 0) continue;
            ok = FD_ISSET(s, &connected);
            break;
        }
    }
    if (!ok)
    {
        closesocket(s);
        return INVALID_SOCKET;
    }
    nonBlocking = 0;
    ioctlsocket(s, FIONBIO, &nonBlocking);
    return s;
}

bool WaitReadable(SOCKET s, long ms)
{
    fd_set set;
    FD_ZERO(&set);
    FD_SET(s, &set);
    const timeval tv{0, ms * 1000};
    return select(0, &set, nullptr, nullptr, &tv) > 0;
}
