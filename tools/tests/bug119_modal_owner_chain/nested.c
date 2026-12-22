/* X11 transient chains for nested Delphi-style modal windows. */
#include <windows.h>
#include <stdio.h>

static HWND create(const char *title, HWND owner, DWORD style, DWORD ex, int size)
{
    HWND w = CreateWindowExA(ex, "NestedModal", title, style, 100, 100, size, size,
                             owner, NULL, GetModuleHandleA(NULL), NULL);
    if (!w) ExitProcess(2);
    ShowWindow(w, ex & WS_EX_NOACTIVATE ? SW_SHOWNOACTIVATE : SW_SHOW);
    return w;
}

static void pump(DWORD ms)
{
    DWORD end = GetTickCount() + ms;
    MSG msg;
    do {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        Sleep(10);
    } while ((LONG)(end - GetTickCount()) > 0);
}

static unsigned long xid(HWND w)
{
    return (ULONG_PTR)GetPropA(w, "__wine_x11_whole_window");
}

int main(void)
{
    WNDCLASSA wc = {0};
    HWND helper, mainwin, outer, inner, leaf;
    DWORD flags = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpfnWndProc = DefWindowProcA;
    wc.lpszClassName = "NestedModal";
    if (!RegisterClassA(&wc)) return 2;
    helper = create("", NULL, flags | WS_MINIMIZEBOX, WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, 0);
    mainwin = create("Document", NULL, WS_OVERLAPPEDWINDOW, 0, 640);
    EnableWindow(helper, FALSE);
    EnableWindow(mainwin, FALSE);
    outer = create("Editor", mainwin, flags, 0, 480);
    pump(200);
    EnableWindow(outer, FALSE);
    inner = create("Create new component", helper, WS_OVERLAPPEDWINDOW, 0, 350);
    pump(200);
    EnableWindow(inner, FALSE);
    leaf = create("Details", helper, WS_OVERLAPPEDWINDOW, 0, 240);
    pump(400);
    if (GetWindow(leaf, GW_OWNER) != helper || GetWindow(inner, GW_OWNER) != helper) return 3;
    printf("READY 0x%lx 0x%lx 0x%lx 0x%lx 0x%lx\n",
           xid(helper), xid(mainwin), xid(outer), xid(inner), xid(leaf));
    fflush(stdout);
    pump(2200);
    DestroyWindow(leaf);
    DestroyWindow(inner);
    DestroyWindow(outer);
    EnableWindow(mainwin, TRUE);

    /* A different framework uses an invisible owner, and disables the
     * document after showing the editor. */
    outer = CreateWindowExA(0, "NestedModal", "Hidden", WS_POPUP, 0, 0, 0, 0,
                            NULL, NULL, wc.hInstance, NULL);
    if (!outer) return 4;
    inner = create("Late modal", outer, WS_OVERLAPPEDWINDOW, 0, 420);
    pump(300);
    EnableWindow(mainwin, FALSE);
    pump(300);
    printf("LATE 0x%lx\n", xid(inner));
    fflush(stdout);
    pump(1400);
    EnableWindow(inner, FALSE);
    leaf = CreateWindowExA(0, "NestedModal", "Offscreen", WS_OVERLAPPEDWINDOW,
                           29000, 29000, 260, 260, helper, NULL, wc.hInstance, NULL);
    if (!leaf) return 5;
    ShowWindow(leaf, SW_SHOW);
    pump(400);
    if (!MonitorFromWindow(leaf, MONITOR_DEFAULTTONULL) ||
        GetWindow(leaf, GW_OWNER) != helper || GetWindow(inner, GW_OWNER) != outer) return 6;
    printf("MIXED 0x%lx\n", xid(leaf));
    fflush(stdout);
    pump(1600);
    DestroyWindow(leaf);
    DestroyWindow(inner);
    DestroyWindow(outer);
    leaf = create("Application modal", NULL, WS_OVERLAPPEDWINDOW, WS_EX_APPWINDOW, 360);
    pump(400);
    if (GetWindow(leaf, GW_OWNER)) return 7;
    printf("UNOWNED 0x%lx\n", xid(leaf));
    fflush(stdout);
    pump(1400);
    EnableWindow(mainwin, TRUE);
    pump(400);
    puts("RELEASED");
    fflush(stdout);
    pump(1400);
    return 0;
}
