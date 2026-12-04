#pragma once
// Native Win32 window polish (isolated from raylib.h to avoid Windows header macro collisions).

namespace cw::ui {

// Sets a dark window class brush, dark title bar attribute, and embedded app icon (resource ID 101)
// so the window never flashes white and always displays the Card Wars icon in the titlebar & taskbar.
void configureDarkWindow(void* nativeHandle);

// Ensures a true borderless WS_POPUP exclusive-fullscreen style covering the full monitor rect above the taskbar.
void enforceExclusiveFullscreen(void* nativeHandle);

// Removes HWND_TOPMOST cleanly when returning from exclusive fullscreen to windowed or borderless modes.
void clearFullscreenTopmost(void* nativeHandle);

} // namespace cw::ui
