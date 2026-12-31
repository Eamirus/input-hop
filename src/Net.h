#pragma once
#include <winsock2.h>
#include <atomic>
#include <cstddef>

// Private, loopback and link-local IPv4 addresses.
bool IsLocalNetwork(in_addr address);
bool SendAll(SOCKET s, const void* data, size_t size);
// INVALID_SOCKET if it did not connect within timeoutMs or stop was set.
SOCKET ConnectWithTimeout(const sockaddr* addr, int size, ULONGLONG timeoutMs, const std::atomic<bool>& stop);
// Waits for an incoming connection, data or a close.
bool WaitReadable(SOCKET s, long ms);
