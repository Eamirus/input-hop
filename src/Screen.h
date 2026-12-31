#pragma once
#include <windows.h>
#include <algorithm>

#include "Link.h"

inline Side Opposite(Side s)
{
    switch (s)
    {
    case Side::Right: return Side::Left;
    case Side::Left: return Side::Right;
    case Side::Top: return Side::Bottom;
    default: return Side::Top;
    }
}

inline bool IsHorizontal(Side s) { return s == Side::Right || s == Side::Left; }

inline RECT VirtualScreen()
{
    const int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    return {x, y, x + GetSystemMetrics(SM_CXVIRTUALSCREEN), y + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
}

inline RECT MonitorRect(POINT near_)
{
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    GetMonitorInfoW(MonitorFromPoint(near_, MONITOR_DEFAULTTONEAREST), &info);
    return info.rcMonitor;
}

inline POINT ClampTo(POINT p, const RECT& r)
{
    return {std::clamp(p.x, r.left, r.right - 1), std::clamp(p.y, r.top, r.bottom - 1)};
}

inline int32_t EdgeRatio(POINT p, Side side)
{
    const RECT v = VirtualScreen();
    const bool h = IsHorizontal(side);
    const LONG pos = h ? p.y - v.top : p.x - v.left;
    const LONG size = std::max<LONG>(1, (h ? v.bottom - v.top : v.right - v.left) - 1);
    return static_cast<int32_t>(std::clamp<long long>(static_cast<long long>(pos) * EdgeScale / size, 0, EdgeScale));
}

// A point slightly inside the edge, so that a shaking hand does not throw the cursor right back.
inline POINT EdgePoint(Side side, int32_t ratio)
{
    constexpr LONG Inset = 4;
    const RECT v = VirtualScreen();
    const long long r = std::clamp<int32_t>(ratio, 0, EdgeScale);
    POINT p{v.left + static_cast<LONG>(r * (v.right - v.left - 1) / EdgeScale),
            v.top + static_cast<LONG>(r * (v.bottom - v.top - 1) / EdgeScale)};
    if (side == Side::Right) p.x = v.right - 1;
    if (side == Side::Left) p.x = v.left;
    if (side == Side::Top) p.y = v.top;
    if (side == Side::Bottom) p.y = v.bottom - 1;

    RECT m = MonitorRect(p);
    InflateRect(&m, -Inset, -Inset);
    return ClampTo(p, m);
}

// The cursor at from tries to reach to: does it hit the given side, with no other monitor behind it?
inline bool CrossesEdge(POINT from, POINT to, Side side, LONG cornerGuard)
{
    const RECT m = MonitorRect(from);
    POINT outside = from;
    bool hit = false;
    // clang-format off
    switch (side)
    {
    case Side::Right:  hit = to.x >= m.right - 1;  outside.x = m.right;    break;
    case Side::Left:   hit = to.x <= m.left;       outside.x = m.left - 1; break;
    case Side::Top:    hit = to.y <= m.top;        outside.y = m.top - 1;  break;
    case Side::Bottom: hit = to.y >= m.bottom - 1; outside.y = m.bottom;   break;
    }
    // clang-format on
    if (!hit || MonitorFromPoint(outside, MONITOR_DEFAULTTONULL)) return false;

    return IsHorizontal(side) ? to.y >= m.top + cornerGuard && to.y < m.bottom - cornerGuard
                              : to.x >= m.left + cornerGuard && to.x < m.right - cornerGuard;
}
