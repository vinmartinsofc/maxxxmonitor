#include "taskbar.h"

#include <shellapi.h>

bool GetTaskbarInfo(TaskbarInfo& out)
{
    HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (tray == nullptr) {
        return false;
    }

    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    abd.hWnd = tray;
    if (!SHAppBarMessage(ABM_GETTASKBARPOS, &abd)) {
        return false;
    }

    out.hwnd = tray;
    out.rect = abd.rc;
    switch (abd.uEdge) {
        case ABE_TOP:   out.edge = TaskbarEdge::Top;    break;
        case ABE_LEFT:  out.edge = TaskbarEdge::Left;   break;
        case ABE_RIGHT: out.edge = TaskbarEdge::Right;  break;
        default:        out.edge = TaskbarEdge::Bottom; break;
    }

    // Clock and system tray area: dock next to it, never on top of it.
    out.hasTrayNotify = false;
    HWND notify = FindWindowExW(tray, nullptr, L"TrayNotifyWnd", nullptr);
    if (notify != nullptr) {
        RECT nr{};
        RECT overlap{};
        if (GetWindowRect(notify, &nr) &&
            nr.right > nr.left && nr.bottom > nr.top &&
            IntersectRect(&overlap, &nr, &out.rect)) {
            out.trayNotify = nr;
            out.hasTrayNotify = true;
        }
    }
    return true;
}
