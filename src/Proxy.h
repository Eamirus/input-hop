#pragma once
#include <winsock2.h>
#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>

// HTTP-прокси, через который второй компьютер выходит в интернет, пока подключён к сети Hotspot.
// Настройки сети этого компьютера не меняет. Передаёт только TCP: голос и игры по UDP через него не идут.
class Proxy
{
public:
    static constexpr uint16_t Port = 45872;

    ~Proxy();
    // Слушает только на этом адресе. Повторный вызов открывает порт заново, начатые соединения не рвутся.
    bool Start(in_addr address);

private:
    void StopListening();

    std::shared_ptr<std::atomic<bool>> m_stop = std::make_shared<std::atomic<bool>>(false);
    std::atomic<bool> m_stopListening{false};
    std::thread m_thread;
};
