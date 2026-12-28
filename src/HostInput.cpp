#include "HostInput.h"

#include <mmsystem.h>
#include <atomic>
#include <bitset>
#include <future>
#include <thread>

#include "Screen.h"

namespace
{
constexpr UINT MsgEnter = WM_APP + 1;
constexpr UINT MsgLeave = WM_APP + 2;
constexpr int HotkeyToggle = 1;
constexpr LONG CornerGuard = 40;
constexpr ULONGLONG StaleEventMs = 50;

Link* g_link = nullptr;
Side g_side = Side::Right;
std::thread g_thread;
DWORD g_threadId = 0;

// Ниже - только поток хука.
bool g_remote = false;
POINT g_park{};
POINT g_edge{};              // Где курсор стоял до парковки или куда вернулся после неё.
bool g_parkSettled = false;  // Пришло первое событие, посчитанное уже от точки парковки.
ULONGLONG g_leftAt = 0;
int32_t g_edgeRatio = 0;
HWND g_cover = nullptr;
std::bitset<256> g_sentKeys;  // Виртуальные коды клавиш, зажатых сейчас на втором компьютере.

bool IsNearer(POINT p, POINT a, POINT b)
{
    const auto dist = [p](POINT q)
    {
        const long long dx = p.x - q.x, dy = p.y - q.y;
        return dx * dx + dy * dy;
    };
    return dist(a) < dist(b);
}

bool AnyButtonDown()
{
    for (int vk : {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2})
        if (GetAsyncKeyState(vk) & 0x8000) return true;
    return false;
}

// Игра или вьюпорт редактора держит мышь: курсор скрыт или заперт в окне.
bool CursorIsCaptured()
{
    CURSORINFO info{};
    info.cbSize = sizeof(info);
    if (GetCursorInfo(&info) && info.flags == 0) return true;

    RECT clip;
    const RECT screen = VirtualScreen();
    return GetClipCursor(&clip)
        && (clip.left > screen.left || clip.top > screen.top || clip.right < screen.right || clip.bottom < screen.bottom);
}

void EnterRemote(int32_t ratio)
{
    g_remote = true;
    g_parkSettled = false;
    g_sentKeys.reset();
    g_edgeRatio = ratio;
    GetCursorPos(&g_edge);
    const RECT m = MonitorRect({0, 0});
    g_park = {(m.left + m.right) / 2, (m.top + m.bottom) / 2};

    Msg msg;
    msg.type = MsgType::Enter;
    msg.a = static_cast<uint8_t>(g_side);
    msg.x = ratio;
    g_link->Post(msg);
    PostThreadMessageW(g_threadId, MsgEnter, 0, 0);
}

void LeaveRemote(int32_t ratio)
{
    if (!g_remote) return;
    g_remote = false;
    ShowWindow(g_cover, SW_HIDE);
    g_edge = EdgePoint(g_side, ratio);
    g_leftAt = GetTickCount64();
    SetCursorPos(g_edge.x, g_edge.y);
}

void PostButton(uint8_t index, bool down)
{
    Msg msg;
    msg.type = MsgType::Button;
    msg.a = index;
    msg.b = down ? 1 : 0;
    g_link->Post(msg);
}

LRESULT CALLBACK MouseHook(int code, WPARAM wParam, LPARAM lParam)
{
    const auto& e = *reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
#ifdef INPUTHOP_TEST_BUILD
    const bool ignore = false;
#else
    const bool ignore = code == HC_ACTION && (e.flags & LLMHF_INJECTED);
#endif
    if (code != HC_ACTION || ignore) return CallNextHookEx(nullptr, code, wParam, lParam);

    if (!g_remote)
    {
        // Windows считает координаты до вызова хука. Событие, посчитанное от точки парковки,
        // но дошедшее после возврата, отбросило бы курсор обратно в центр экрана.
        if (wParam == WM_MOUSEMOVE && GetTickCount64() - g_leftAt < StaleEventMs && IsNearer(e.pt, g_park, g_edge)) return 1;

        POINT cur;
        if (wParam == WM_MOUSEMOVE && GetCursorPos(&cur) && CrossesEdge(cur, e.pt, g_side, CornerGuard)
            && !AnyButtonDown() && !CursorIsCaptured())
        {
            EnterRemote(EdgeRatio(e.pt, g_side));
            return 1;
        }
        return CallNextHookEx(nullptr, code, wParam, lParam);
    }

    Msg msg;
    switch (wParam)
    {
    case WM_MOUSEMOVE:
    {
        // Событие съедается, курсор стоит на месте, поэтому разница с ним и есть сдвиг мыши.
        POINT cur;
        if ((e.pt.x == g_park.x && e.pt.y == g_park.y) || !GetCursorPos(&cur)) break;
        if (!g_parkSettled)
        {
            // Та же гонка при уходе: событие посчитано ещё от края экрана.
            if (IsNearer(e.pt, g_edge, g_park)) cur = g_edge;
            else g_parkSettled = true;
        }
        msg.type = MsgType::Move;
        msg.x = e.pt.x - cur.x;
        msg.y = e.pt.y - cur.y;
        if (msg.x || msg.y) g_link->Post(msg);
        break;
    }
    case WM_LBUTTONDOWN: PostButton(0, true); break;
    case WM_LBUTTONUP: PostButton(0, false); break;
    case WM_RBUTTONDOWN: PostButton(1, true); break;
    case WM_RBUTTONUP: PostButton(1, false); break;
    case WM_MBUTTONDOWN: PostButton(2, true); break;
    case WM_MBUTTONUP: PostButton(2, false); break;
    case WM_XBUTTONDOWN:
    case WM_XBUTTONUP:
        PostButton(HIWORD(e.mouseData) == XBUTTON2 ? 4 : 3, wParam == WM_XBUTTONDOWN);
        break;
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
        msg.type = MsgType::Wheel;
        msg.a = wParam == WM_MOUSEHWHEEL ? 1 : 0;
        msg.x = static_cast<int16_t>(HIWORD(e.mouseData));
        g_link->Post(msg);
        break;
    }
    return 1;
}

LRESULT CALLBACK KeyboardHook(int code, WPARAM wParam, LPARAM lParam)
{
    const auto& e = *reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
    if (code != HC_ACTION || !g_remote || (e.flags & LLKHF_INJECTED) || e.vkCode > 255)
        return CallNextHookEx(nullptr, code, wParam, lParam);

    // Съеденные нажатия Windows не учитывает. Значит, если клавиша для неё зажата, нажали её ещё до ухода курсора:
    // отпускание нужно этому компьютеру, а автоповтор не нужен никому.
    const bool down = !(e.flags & LLKHF_UP);
    if (GetAsyncKeyState(static_cast<int>(e.vkCode)) & 0x8000) return down ? 1 : CallNextHookEx(nullptr, code, wParam, lParam);

    // Ненастоящие Ctrl и Shift, которые Windows добавляет к AltGr и цифровому блоку. Второй компьютер добавит свои.
    if (e.scanCode > 0xFF) return 1;

    // RegisterHotKey здесь не сработает: Ctrl и Alt съедены.
    if (down && e.vkCode == VK_HOME && (g_sentKeys[VK_LCONTROL] || g_sentKeys[VK_RCONTROL])
        && (g_sentKeys[VK_LMENU] || g_sentKeys[VK_RMENU]))
    {
        PostThreadMessageW(g_threadId, WM_HOTKEY, HotkeyToggle, 0);
        return 1;
    }

    g_sentKeys[e.vkCode] = down;
    Msg msg;
    msg.type = MsgType::Key;
    // У правого Shift хук ставит признак расширенной, хотя такого скан-кода нет.
    msg.a = (e.flags & LLKHF_EXTENDED) && e.vkCode != VK_RSHIFT ? 1 : 0;
    msg.b = down ? 1 : 0;
    msg.x = static_cast<int32_t>(e.scanCode);
    msg.y = static_cast<int32_t>(e.vkCode);
    g_link->Post(msg);
    return 1;
}

// Почти прозрачное окно под припаркованным курсором: у него пустой курсор, поэтому стрелки не видно.
HWND CreateCover()
{
    static const HCURSOR blank = []
    {
        BYTE andMask[128], xorMask[128]{};
        std::fill(std::begin(andMask), std::end(andMask), BYTE{0xFF});
        return CreateCursor(GetModuleHandleW(nullptr), 0, 0, 32, 32, andMask, xorMask);
    }();

    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = blank;
    wc.lpszClassName = L"InputHopCover";
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                wc.lpszClassName, L"", WS_POPUP, 0, 0, 100, 100, nullptr, nullptr, wc.hInstance, nullptr);
    if (hwnd) SetLayeredWindowAttributes(hwnd, 0, 1, LWA_ALPHA);
    return hwnd;
}

void ThreadMain(std::promise<bool> ready)
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    g_threadId = GetCurrentThreadId();
    MSG m;
    PeekMessageW(&m, nullptr, WM_USER, WM_USER, PM_NOREMOVE);

    g_remote = false;
    g_cover = CreateCover();
    timeBeginPeriod(1);
    RegisterHotKey(nullptr, HotkeyToggle, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_HOME);
    const HHOOK hook = SetWindowsHookExW(WH_MOUSE_LL, MouseHook, GetModuleHandleW(nullptr), 0);
    const HHOOK keyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardHook, GetModuleHandleW(nullptr), 0);
    const bool hooked = hook && keyboardHook;
    ready.set_value(hooked);

    while (hooked && GetMessageW(&m, nullptr, 0, 0) > 0)
    {
        if (m.hwnd == nullptr && m.message == MsgEnter)
        {
            if (!g_remote) continue;
            SetWindowPos(g_cover, HWND_TOPMOST, g_park.x - 50, g_park.y - 50, 100, 100, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            SetCursorPos(g_park.x, g_park.y);
        }
        else if (m.hwnd == nullptr && m.message == MsgLeave)
        {
            LeaveRemote(static_cast<int32_t>(m.lParam));
        }
        else if (m.hwnd == nullptr && m.message == WM_HOTKEY)
        {
            if (g_remote)
            {
                Msg leave;
                leave.type = MsgType::Leave;
                g_link->Post(leave);
                LeaveRemote(g_edgeRatio);
            }
            else if (!AnyButtonDown())
            {
                EnterRemote(EdgeScale / 2);
            }
        }
        else
        {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }

    if (hook) UnhookWindowsHookEx(hook);
    if (keyboardHook) UnhookWindowsHookEx(keyboardHook);
    LeaveRemote(g_edgeRatio);
    UnregisterHotKey(nullptr, HotkeyToggle);
    timeEndPeriod(1);
    if (g_cover) DestroyWindow(g_cover);
    g_cover = nullptr;
}
}

bool HostInput::Start(Link& link, Side side)
{
    g_link = &link;
    g_side = side;
    std::promise<bool> ready;
    auto result = ready.get_future();
    g_thread = std::thread(ThreadMain, std::move(ready));
    return result.get();
}

void HostInput::Stop()
{
    if (!g_thread.joinable()) return;
    PostThreadMessageW(g_threadId, WM_QUIT, 0, 0);
    g_thread.join();
}

void HostInput::OnGuestLeave(int32_t ratio)
{
    PostThreadMessageW(g_threadId, MsgLeave, 0, ratio);
}
