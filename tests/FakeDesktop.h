#pragma once
#include <algorithm>
#include <climits>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "Desktop.h"

// An invented desktop: remembers where the cursor is and writes down everything that would be replayed.
class FakeDesktop final : public Desktop
{
public:
    std::vector<RECT> monitors{{0, 0, 1000, 800}};
    POINT cursor{};
    ULONGLONG now = 1000;

    std::vector<std::string> Take() { return std::exchange(m_log, {}); }

    [[nodiscard]] RECT VirtualScreen() const override
    {
        RECT all = monitors.front();
        for (const RECT& m : monitors)
        {
            all.left = std::min(all.left, m.left);
            all.top = std::min(all.top, m.top);
            all.right = std::max(all.right, m.right);
            all.bottom = std::max(all.bottom, m.bottom);
        }
        return all;
    }

    [[nodiscard]] RECT MonitorRect(POINT p) const override
    {
        const auto distance = [p](const RECT& m)
        {
            const long long dx = p.x - std::clamp(p.x, m.left, m.right - 1), dy = p.y - std::clamp(p.y, m.top, m.bottom - 1);
            return dx * dx + dy * dy;
        };
        return *std::ranges::min_element(monitors, {}, distance);
    }

    [[nodiscard]] bool HasMonitor(POINT p) const override
    {
        return std::ranges::any_of(monitors, [p](const RECT& m) { return PtInRect(&m, p) != FALSE; });
    }

    void ReadCursor(POINT& p) const override { p = cursor; }
    [[nodiscard]] ULONGLONG NowMs() const override { return now; }

    void Send(INPUT input) override { m_log.push_back(input.type == INPUT_MOUSE ? Mouse(input.mi) : Key(input.ki)); }

private:
    std::string Mouse(const MOUSEINPUT& in)
    {
        switch (in.dwFlags)
        {
        case MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK:
        {
            // This is how Windows turns 0..65535 back into pixels.
            const RECT v = VirtualScreen();
            cursor = {v.left + MulDivDown(in.dx, v.right - v.left), v.top + MulDivDown(in.dy, v.bottom - v.top)};
            return "move " + std::to_string(cursor.x) + "," + std::to_string(cursor.y);
        }
        case MOUSEEVENTF_LEFTDOWN: return "left down";
        case MOUSEEVENTF_LEFTUP: return "left up";
        case MOUSEEVENTF_RIGHTDOWN: return "right down";
        case MOUSEEVENTF_RIGHTUP: return "right up";
        case MOUSEEVENTF_MIDDLEDOWN: return "middle down";
        case MOUSEEVENTF_MIDDLEUP: return "middle up";
        case MOUSEEVENTF_XDOWN: return "x" + std::to_string(in.mouseData) + " down";
        case MOUSEEVENTF_XUP: return "x" + std::to_string(in.mouseData) + " up";
        case MOUSEEVENTF_WHEEL: return "wheel " + std::to_string(static_cast<int>(in.mouseData));
        case MOUSEEVENTF_HWHEEL: return "hwheel " + std::to_string(static_cast<int>(in.mouseData));
        default: return "unexpected mouse flags " + std::to_string(in.dwFlags);
        }
    }

    static std::string Key(const KEYBDINPUT& in)
    {
        const bool scan = in.dwFlags & KEYEVENTF_SCANCODE;
        char text[64];
        std::snprintf(text, sizeof(text), "%s %02X%s %s", scan ? "scan" : "vk", scan ? in.wScan : in.wVk,
                      in.dwFlags & KEYEVENTF_EXTENDEDKEY ? " ext" : "", in.dwFlags & KEYEVENTF_KEYUP ? "up" : "down");
        return text;
    }

    static LONG MulDivDown(LONG absolute, LONG size)
    {
        return static_cast<LONG>(static_cast<long long>(absolute) * size / 65536);
    }

    std::vector<std::string> m_log;
};
