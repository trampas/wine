#include <stdio.h>
#include <windows.h>

static const char *cls = "Bug119ModalOwnerChainClass";

static LRESULT CALLBACK wndproc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    if (msg == WM_CLOSE)
    {
        DestroyWindow(hwnd);
        return 0;
    }
    if (msg == WM_DESTROY)
    {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wparam, lparam);
}

static HWND create_window(DWORD ex_style, DWORD style, int x, int y, int w, int h, HWND owner, const char *name)
{
    HWND hwnd = CreateWindowExA(ex_style, cls, name, style, x, y, w, h, owner, NULL, GetModuleHandleA(NULL), NULL);
    if (!hwnd)
    {
        printf("create_failed=%s err=%lu\n", name, GetLastError());
        ExitProcess(2);
    }
    return hwnd;
}

int main(void)
{
    WNDCLASSA wc = {0};
    HWND coordinator, prefs, redirector, filedlg;
    unsigned long xid_coord = 0, xid_prefs = 0, xid_redirector = 0, xid_filedlg = 0;
    MSG msg;
    DWORD start;

    wc.lpfnWndProc = wndproc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = cls;
    wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);

    if (!RegisterClassA(&wc))
    {
        printf("register_failed err=%lu\n", GetLastError());
        return 2;
    }

    /* 1x1 hidden coordinator at top of owner chain. */
    coordinator = create_window(0, WS_POPUP, 5, 5, 1, 1, NULL, "coordinator");
    ShowWindow(coordinator, SW_SHOW);
    EnableWindow(coordinator, FALSE);

    prefs = create_window(0, WS_POPUP | WS_CAPTION | WS_VISIBLE, 100, 100, 600, 420, coordinator, "prefs");
    ShowWindow(prefs, SW_SHOW);

    /* Simulate a modal owner by disabling the parent. */
    EnableWindow(prefs, FALSE);

    /* Intermediary redirector in the owner chain (large non-tiny popup). */
    redirector = create_window(0, WS_POPUP | WS_VISIBLE, 110, 110, 560, 380, prefs, "redirector");
    ShowWindow(redirector, SW_SHOW);
    EnableWindow(redirector, FALSE);

    /* File dialog analogue owned by redirector, not directly by prefs. */
    filedlg = create_window(WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT,
                            WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                            140, 140, 420, 260, redirector, "filedlg");
    ShowWindow(filedlg, SW_SHOW);

    xid_coord = (unsigned long)(ULONG_PTR)GetPropA(coordinator, "__wine_x11_whole_window");
    xid_prefs = (unsigned long)(ULONG_PTR)GetPropA(prefs, "__wine_x11_whole_window");
    xid_redirector = (unsigned long)(ULONG_PTR)GetPropA(redirector, "__wine_x11_whole_window");
    xid_filedlg = (unsigned long)(ULONG_PTR)GetPropA(filedlg, "__wine_x11_whole_window");

    printf("coord_hwnd=%p coord_xid=0x%lx\n", coordinator, xid_coord);
    printf("prefs_hwnd=%p prefs_xid=0x%lx\n", prefs, xid_prefs);
    printf("redirector_hwnd=%p redirector_xid=0x%lx\n", redirector, xid_redirector);
    printf("filedlg_hwnd=%p filedlg_xid=0x%lx\n", filedlg, xid_filedlg);
    printf("READY\n");
    fflush(stdout);

    start = GetTickCount();
    while (GetTickCount() - start < 15000)
    {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        Sleep(10);
    }

    return 0;
}
