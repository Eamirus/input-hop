#include "Desktop.h"

RECT WindowsDesktop::VirtualScreen() const
{
    const int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    return {x, y, x + GetSystemMetrics(SM_CXVIRTUALSCREEN), y + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
}

RECT WindowsDesktop::MonitorRect(POINT p) const
{
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &info);
    return info.rcMonitor;
}

bool WindowsDesktop::HasMonitor(POINT p) const { return MonitorFromPoint(p, MONITOR_DEFAULTTONULL) != nullptr; }

void WindowsDesktop::ReadCursor(POINT& p) const { GetCursorPos(&p); }

ULONGLONG WindowsDesktop::NowMs() const { return GetTickCount64(); }

void WindowsDesktop::Send(INPUT input) { SendInput(1, &input, sizeof(input)); }
