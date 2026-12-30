/* Delphi-style modal dialogs under a real Mutter: unmapped disabled windows,
 * owners disabled or enabled while the dialog is mapped, ambiguous owners.
 * Each phase prints its X windows, then waits for the script to create a file. */
#include <windows.h>
#include <stdio.h>

static HWND create(const char *title, HWND owner, DWORD style, DWORD ex, int w, int h, int cmd)
{
    HWND hwnd = CreateWindowExA(ex, "MutterModal", title, style, 100, 100, w, h,
                                owner, NULL, GetModuleHandleA(NULL), NULL);
    if (!hwnd) ExitProcess(2);
    if (cmd) ShowWindow(hwnd, cmd);
    return hwnd;
}

static void pump(DWORD ms)
{
    DWORD end = GetTickCount() + ms;
    MSG msg;
    do {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        Sleep(10);
    } while ((LONG)(end - GetTickCount()) > 0);
}

static unsigned long xid(HWND w)
{
    return (ULONG_PTR)GetPropA(w, "__wine_x11_whole_window");
}

static void phase(const char *name, HWND mainwin, HWND dialog)
{
    char path[64];
    int i;
    pump(500);
    printf("%s 0x%lx 0x%lx\n", name, xid(mainwin), xid(dialog));
    fflush(stdout);
    sprintf(path, "done.%s", name);
    for (i = 0; i < 100 && GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES; ++i) pump(100);
    if (!IsWindowVisible(dialog)) ExitProcess(3);
}

int main(void)
{
    const DWORD popup = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    HWND helper, mainwin, stray, layered, second, dialog;
    WNDCLASSA wc = {0};

    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpfnWndProc = DefWindowProcA;
    wc.lpszClassName = "MutterModal";
    if (!RegisterClassA(&wc)) return 2;
    helper = create("", NULL, popup | WS_MINIMIZEBOX, WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, 0, 0, SW_SHOWNOACTIVATE);
    /* borderless, as Altium draws its own frame */
    mainwin = create("Main", NULL, WS_POPUP | WS_SYSMENU, WS_EX_APPWINDOW, 800, 700, SW_SHOW);
    pump(500);

    /* the owner is disabled after the dialog is mapped */
    dialog = create("Late", helper, WS_POPUP | WS_SYSMENU, 0, 400, 300, SW_SHOW);
    pump(500);
    EnableWindow(helper, FALSE);
    EnableWindow(mainwin, FALSE);
    phase("LATE", mainwin, dialog);
    EnableWindow(mainwin, TRUE);
    EnableWindow(helper, TRUE);
    phase("RELEASED", mainwin, dialog);
    DestroyWindow(dialog);

    /* visible Win32 windows that have no mapped X window */
    stray = create("", NULL, WS_POPUP, 0, 0, 0, SW_SHOWNOACTIVATE);
    layered = create("Layered", NULL, WS_POPUP, WS_EX_LAYERED, 210, 210, SW_SHOWNOACTIVATE);
    EnableWindow(helper, FALSE);
    EnableWindow(mainwin, FALSE);
    EnableWindow(stray, FALSE);
    EnableWindow(layered, FALSE);
    dialog = create("Stray", helper, WS_POPUP | WS_SYSMENU, 0, 400, 300, SW_SHOW);
    phase("STRAY", mainwin, dialog);
    DestroyWindow(dialog);
    DestroyWindow(stray);
    DestroyWindow(layered);

    /* two real documents, no owner can be inferred */
    EnableWindow(mainwin, TRUE);
    second = create("Second", NULL, WS_POPUP | WS_SYSMENU, WS_EX_APPWINDOW, 780, 680, SW_SHOW);
    EnableWindow(second, FALSE);
    EnableWindow(mainwin, FALSE);
    dialog = create("Ambiguous", helper, WS_POPUP | WS_SYSMENU, 0, 400, 300, SW_SHOW);
    phase("AMBIGUOUS", mainwin, dialog);
    return 0;
}
