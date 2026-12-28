#pragma once
#include <windows.h>
#include <vector>

#include "Link.h"

// Второй компьютер: воспроизводит присланный ввод и возвращает мышь, когда курсор уходит обратно за край.
class GuestInput
{
public:
    GuestInput(Link& link, int speedPercent) : m_link(link), m_speed(speedPercent / 100.0) {}

    void Handle(const Msg& msg);
    void ReleaseAll();

private:
    void Move(int32_t dx, int32_t dy);
    void Button(uint8_t index, bool down);
    void Key(const Msg& msg);
    void PlaceCursor(POINT p);

    Link& m_link;
    double m_speed;
    double m_restX = 0, m_restY = 0;
    bool m_inside = false;
    Side m_returnSide = Side::Left;
    POINT m_pos{};
    ULONGLONG m_lastMove = 0;
    unsigned m_held = 0;
    std::vector<Msg> m_heldKeys;
};
