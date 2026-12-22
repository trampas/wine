// Check the visible selection after two rapid, distinct presents on a child window.
#include <windows.h>
#include <d3d11.h>
#include <cstdio>
#include <cstdlib>

static void check(HRESULT hr)
{
    if (SUCCEEDED(hr)) return;
    fprintf(stderr, "D3D11 error %#lx\n", hr);
    exit(2);
}

int main()
{
    WNDCLASSW wc = {};
    DXGI_SWAP_CHAIN_DESC desc = {};
    IDXGISwapChain *chain;
    ID3D11Device *device;
    ID3D11DeviceContext *context;
    ID3D11Texture2D *buffer;
    ID3D11RenderTargetView *view;
    unsigned int stale[2] = {};

    SetProcessDPIAware();
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"SelectionTest";
    if (!RegisterClassW(&wc)) return 2;
    HWND parent = CreateWindowW(wc.lpszClassName, L"Selection", WS_POPUP, 10, 10, 320, 240,
                                nullptr, nullptr, wc.hInstance, nullptr);
    HWND child = CreateWindowW(wc.lpszClassName, L"", WS_CHILD | WS_VISIBLE, 10, 10, 300, 220,
                               parent, nullptr, wc.hInstance, nullptr);
    if (!parent || !child) return 2;
    ShowWindow(parent, SW_SHOWNOACTIVATE);
    desc.OutputWindow = child;
    desc.Windowed = TRUE;
    desc.BufferCount = 1;
    desc.BufferDesc.Width = 300;
    desc.BufferDesc.Height = 220;
    desc.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.Flags = DXGI_SWAP_CHAIN_FLAG_GDI_COMPATIBLE;
    check(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
            &desc, &chain, &device, nullptr, &context));
    check(chain->GetBuffer(0, IID_PPV_ARGS(&buffer)));
    check(device->CreateRenderTargetView(buffer, nullptr, &view));

    auto present = [&](int red)
    {
        float color[] = {red / 255.f, 0.25f, 0.25f, 1.f};
        context->ClearRenderTargetView(view, color);
        check(chain->Present(0, 0));
    };

    for (unsigned int i = 0; i < 64; ++i)
    {
        MSG msg = {};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        msg.hwnd = child;
        msg.message = WM_LBUTTONDOWN;
        DispatchMessageW(&msg);
        for (int j = 0; j < 30; ++j) present(170 + j);
        if (i & 2) Sleep(60); // also release after pausing at the end of a drag

        // Alternate between dispatch and a drag loop consuming the release.
        if (!PostMessageW(child, WM_LBUTTONUP, 0, 0)
                || !PeekMessageW(&msg, child, WM_LBUTTONUP, WM_LBUTTONUP, PM_REMOVE)) return 2;
        if (!(i & 1)) DispatchMessageW(&msg);
        present(204); // erase the box
        Sleep(10);
        present(60 + i); // highlight selected parts, with no subsequent frame

        DWORD start = GetTickCount();
        COLORREF pixel;
        do
        {
            Sleep(1);
            HDC dc = GetDC(child);
            pixel = GetPixel(dc, 140, 100);
            ReleaseDC(child, dc);
            if (pixel == CLR_INVALID) return 2;
        } while (GetRValue(pixel) != 60 + i && GetTickCount() - start < 100);
        if (GetRValue(pixel) != 60 + i) ++stale[i & 1];
    }
    printf("Stale frames: dispatched %u/32, consumed %u/32\n", stale[0], stale[1]);
    view->Release();
    buffer->Release();
    context->Release();
    chain->Release();
    device->Release();
    DestroyWindow(parent);
    return !!(stale[0] + stale[1]);
}
