// An offscreen dialog draws the background and content without receiving input.
// Build beside x64 DXVK d3d9.dll with -static -ld3d9 -lgdi32 -luser32.
// tools/test-xvfb env WINE_VULKAN_WAIT_OFFSCREEN=damage WINEDLLOVERRIDES=d3d9=n build64/wine /path/dialog.exe
#include <windows.h>
#include <d3d9.h>
#include <cstdio>

int main()
{
    WNDCLASSW wc = {};
    D3DPRESENT_PARAMETERS params = {};
    IDirect3DDevice9 *device = nullptr;
    unsigned int stale = 0;

    SetProcessDPIAware();
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"DialogPresent";
    if (!RegisterClassW(&wc)) return 2;
    HWND parent = CreateWindowW(wc.lpszClassName, L"Dialog", WS_POPUP | WS_VISIBLE,
                                10, 10, 680, 520, nullptr, nullptr, wc.hInstance, nullptr);
    HWND child = CreateWindowW(wc.lpszClassName, L"", WS_CHILD | WS_VISIBLE,
                               20, 20, 640, 480, parent, nullptr, wc.hInstance, nullptr);
    if (!parent || !child) return 2;
    UpdateWindow(parent);
    UpdateWindow(child);
    IDirect3D9 *d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (!d3d) return 2;
    params.Windowed = TRUE;
    params.hDeviceWindow = child;
    params.BackBufferWidth = 640;
    params.BackBufferHeight = 480;
    params.BackBufferFormat = D3DFMT_X8R8G8B8;
    params.BackBufferCount = 1;
    params.SwapEffect = D3DSWAPEFFECT_COPY;
    params.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    if (FAILED(d3d->CreateDevice(0, D3DDEVTYPE_HAL, child, D3DCREATE_HARDWARE_VERTEXPROCESSING,
                                 &params, &device))) return 2;

    for (unsigned int i = 0; i < 64; ++i)
    {
        D3DCOLOR colors[] = {0xffffffff, D3DCOLOR_XRGB(64 + i, 0, 0)};
        for (auto color : colors)
        {
            if (FAILED(device->Clear(0, nullptr, D3DCLEAR_TARGET, color, 1.f, 0))
                    || FAILED(device->Present(nullptr, nullptr, nullptr, nullptr))) return 2;
        }
        DWORD start = GetTickCount();
        do
        {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
            Sleep(5);
        } while (GetTickCount() - start < 120);

        HDC dc = GetDC(nullptr);
        COLORREF pixel = GetPixel(dc, 350, 270);
        ReleaseDC(nullptr, dc);
        if (pixel == CLR_INVALID) return 2;
        if (pixel != RGB(64 + i, 0, 0)) ++stale;
    }
    printf("Stale dialog frames %u/64\n", stale);
    device->Release();
    d3d->Release();
    DestroyWindow(parent);
    return stale != 0;
}
