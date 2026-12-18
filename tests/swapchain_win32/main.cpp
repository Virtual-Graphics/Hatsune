#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../swapchain_present.hpp"
#include <windows.h>

auto main() -> int
{
    auto const instance = GetModuleHandleW(nullptr);
    WNDCLASSW window_class{};
    window_class.lpfnWndProc = DefWindowProcW;
    window_class.hInstance = instance;
    window_class.lpszClassName = L"HatsuneSwapchainTest";
    if (!RegisterClassW(&window_class))
        return 1;
    auto const window = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, window_class.lpszClassName,
                                        L"Hatsune Win32 test", WS_POPUP, -512, -512, 128, 96,
                                        nullptr, nullptr, instance, nullptr);
    if (!window)
    {
        UnregisterClassW(window_class.lpszClassName, instance);
        return 1;
    }
    ShowWindow(window, SW_SHOWNOACTIVATE);
    auto extent = [&]() -> hs::Extent2D {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        RECT rect{};
        if (!GetClientRect(window, &rect))
            return {};
        return {static_cast<hs::u32>(rect.right - rect.left), static_cast<hs::u32>(rect.bottom - rect.top)};
    };
    auto const result = present(hs::NativeWindowInfoWin32{.hwnd = window}, extent, [&] {
        SetWindowPos(window, nullptr, 0, 0, 144, 112, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    });
    DestroyWindow(window);
    UnregisterClassW(window_class.lpszClassName, instance);
    return result;
}
