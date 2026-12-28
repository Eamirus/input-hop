#pragma once
#include <winsock2.h>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

// Своя точка доступа Wi-Fi для второго компьютера, через Wi-Fi Direct.
// Это не «Мобильный хот-спот» Windows: подключение этого компьютера не затрагивается, а интернет даёт отдельно Proxy.
class Hotspot
{
public:
    // onChange вызывается из рабочего потока, когда меняется Text().
    explicit Hotspot(std::function<void()> onChange) : m_onChange(std::move(onChange)) {}
    ~Hotspot();

    // Пустой пароль выключает точку доступа.
    void Set(const std::wstring& password);
    std::wstring Text();

    // Это адрес нашего компьютера в сети точки доступа?
    static bool IsOwnAddress(in_addr address);

private:
    void ThreadMain();
    void SetText(const std::wstring& text);

    std::function<void()> m_onChange;
    std::mutex m_mutex;
    std::condition_variable m_signal;
    std::wstring m_password;
    bool m_quit = false;
    std::wstring m_text;
    std::thread m_thread;
};
