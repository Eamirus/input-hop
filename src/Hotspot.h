#pragma once
#include <winsock2.h>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

// Own Wi-Fi access point for the second computer, through Wi-Fi Direct.
// This is not the Windows Mobile hotspot: this computer's connection is not affected, and Proxy provides the internet separately.
class Hotspot
{
public:
    // onChange is called from the worker thread when Text() changes.
    explicit Hotspot(std::function<void()> onChange) : m_onChange(std::move(onChange)) {}
    ~Hotspot();

    // An empty password turns the access point off.
    void Set(const std::wstring& password);
    std::wstring Text();

    // Is this our computer's address on the access point network?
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
