#pragma once
#include <winsock2.h>
#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>

// HTTP proxy that gives the second computer internet access while it is connected to the Hotspot network.
// Does not change this computer's network settings. Carries only TCP: voice and games over UDP do not go through it.
class Proxy
{
public:
    static constexpr uint16_t Port = 45872;

    ~Proxy();
    // Listens only on this address. Calling it again reopens the port; connections already started are not dropped.
    bool Start(in_addr address);

private:
    void StopListening();

    std::shared_ptr<std::atomic<bool>> m_stop = std::make_shared<std::atomic<bool>>(false);
    std::atomic<bool> m_stopListening{false};
    std::thread m_thread;
};
