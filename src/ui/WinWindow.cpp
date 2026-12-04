#include "ui/WinWindow.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace cw::ui {

void configureDarkWindow(void* nativeHandle) {
    if (!nativeHandle) return;
    HWND hwnd = static_cast<HWND>(nativeHandle);

    // Replace the default white class background brush with deep twilight plum so WM_ERASEBKGND never flashes white.
    static HBRUSH s_darkBrush = CreateSolidBrush(RGB(16, 12, 28));
    if (s_darkBrush) {
        SetClassLongPtrW(hwnd, GCLP_HBRBACKGROUND, reinterpret_cast<LONG_PTR>(s_darkBrush));
    }

    // Apply embedded multi-resolution Card Wars icon resource (ID 101 from assets/app_icon.rc) to titlebar & taskbar.
    if (HINSTANCE hInst = GetModuleHandleW(nullptr)) {
        static HICON s_bigIcon = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(101), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE | LR_SHARED));
        static HICON s_smallIcon = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(101), IMAGE_ICON,
                                                                 GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
        if (s_bigIcon) SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(s_bigIcon));
        if (s_smallIcon) SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(s_smallIcon));
    }

    // Opt into dark window frame / caption on Windows 10/11 via dynamic lookup (no extra linker dependency).
    HMODULE dwm = LoadLibraryA("dwmapi.dll");
    if (dwm) {
        using DwmSetAttrFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
        const auto proc = reinterpret_cast<void*>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
        auto fn = reinterpret_cast<DwmSetAttrFn>(proc);
        if (fn) {
            const BOOL dark = TRUE;
            constexpr DWORD kDarkMode20 = 20; // Windows 10 2004+ / Windows 11
            constexpr DWORD kDarkMode19 = 19; // Earlier Windows 10 builds
            constexpr DWORD kCaptionColor = 35; // Windows 11 caption color
            if (FAILED(fn(hwnd, kDarkMode20, &dark, sizeof(dark)))) {
                fn(hwnd, kDarkMode19, &dark, sizeof(dark));
            }
            const COLORREF caption = RGB(34, 24, 50);
            fn(hwnd, kCaptionColor, &caption, sizeof(caption));
        }
        FreeLibrary(dwm);
    }
}

void enforceExclusiveFullscreen(void* nativeHandle) {
    if (!nativeHandle) return;
    HWND hwnd = static_cast<HWND>(nativeHandle);
    HMONITOR hmon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hmon, &mi)) return;

    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    style &= ~(WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU | WS_BORDER | WS_DLGFRAME);
    style |= WS_POPUP;
    SetWindowLongPtrW(hwnd, GWL_STYLE, style);

    LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    ex &= ~(WS_EX_DLGMODALFRAME | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE);
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex);

    SetWindowPos(hwnd, HWND_TOPMOST, mi.rcMonitor.left, mi.rcMonitor.top,
                 mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                 SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    SetForegroundWindow(hwnd);
}

void clearFullscreenTopmost(void* nativeHandle) {
    if (!nativeHandle) return;
    HWND hwnd = static_cast<HWND>(nativeHandle);
    SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

} // namespace cw::ui

#else

namespace cw::ui {
void configureDarkWindow(void*) {}
void enforceExclusiveFullscreen(void*) {}
void clearFullscreenTopmost(void*) {}
} // namespace cw::ui

#endif
