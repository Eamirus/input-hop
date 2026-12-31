#pragma once
#include <windows.h>

// What the edge geometry and GuestInput need from Windows. The tests replace it with an invented desktop.
class Desktop
{
public:
    Desktop() = default;
    virtual ~Desktop() = default;
    Desktop(const Desktop&) = delete;
    Desktop& operator=(const Desktop&) = delete;

    // The rectangle around all monitors.
    [[nodiscard]] virtual RECT VirtualScreen() const = 0;
    // The monitor under the point, or the nearest one.
    [[nodiscard]] virtual RECT MonitorRect(POINT p) const = 0;
    [[nodiscard]] virtual bool HasMonitor(POINT p) const = 0;
    // Does not change p if Windows does not tell the position.
    virtual void ReadCursor(POINT& p) const = 0;
    [[nodiscard]] virtual ULONGLONG NowMs() const = 0;
    virtual void Send(INPUT input) = 0;
};

class WindowsDesktop final : public Desktop
{
public:
    [[nodiscard]] RECT VirtualScreen() const override;
    [[nodiscard]] RECT MonitorRect(POINT p) const override;
    [[nodiscard]] bool HasMonitor(POINT p) const override;
    void ReadCursor(POINT& p) const override;
    [[nodiscard]] ULONGLONG NowMs() const override;
    void Send(INPUT input) override;
};
