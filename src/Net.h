#pragma once
#include <winsock2.h>
#include <atomic>
#include <cstddef>

bool SendAll(SOCKET s, const void* data, size_t size);
// INVALID_SOCKET, если не вышло за timeoutMs или поднят stop.
SOCKET ConnectWithTimeout(const sockaddr* addr, int size, ULONGLONG timeoutMs, const std::atomic<bool>& stop);
// Ждёт входящее подключение, данные или закрытие.
bool WaitReadable(SOCKET s, long ms);
