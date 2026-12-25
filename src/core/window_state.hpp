#pragma once

#include <algorithm>
#include <fstream>
#include <raylib.h>

// ============================================================================
// WindowState — the window reopens as it was closed
// ============================================================================
// Six numbers in window.ini, in the folder the game is run from: width,
// height, maximised, fullscreen, and where its top left corner was. Read after the window is made and written
// as it closes. A headless run does neither, so its size is always the
// scenario's.
//
// The size and place kept are the last ORDINARY ones. A maximised window reports the size
// of the screen, and saving that would leave nothing to go back to when it is
// un-maximised.
// ============================================================================

// FULLSCREEN IS BORDERLESS: a plain window the size of the monitor. raylib's
// ToggleFullscreen instead switches the monitor to the mode nearest the
// window's size, so a 1500x800 window went fullscreen at 1366x768. Always
// toggle through here.
inline bool isFullscreen() { return IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE); }

inline void toggleFullscreen() {
  static bool wasMaximised = false;
  if (!isFullscreen()) {
    // raylib keeps the size to come back to, so give it the ordinary one.
    wasMaximised = IsWindowMaximized();
    if (wasMaximised)
      RestoreWindow();
    ToggleBorderlessWindowed();
    // raylib also pins it above every other window; alt-tab must still work.
    ClearWindowState(FLAG_WINDOW_TOPMOST);
  } else {
    ToggleBorderlessWindowed();
    if (wasMaximised)
      MaximizeWindow();
  }
}

struct WindowState {
  static constexpr const char *kFile = "window.ini";
  static constexpr int kTitleBar = 32; // kept on screen, or it cannot be dragged

  int width = 0, height = 0; // 0: nothing saved
  bool maximised = false, fullscreen = false;
  int x = kUnplaced, y = kUnplaced;
  static constexpr int kUnplaced = -100000;

  bool load(const char *path) {
    WindowState s;
    std::ifstream in(path);
    if (!(in >> s.width >> s.height >> s.maximised >> s.fullscreen) ||
        s.width <= 0 || s.height <= 0)
      return false;
    if (!(in >> s.x >> s.y)) // a file from before it kept the place
      s.x = s.y = kUnplaced;
    *this = s;
    return true;
  }
  void save(const char *path) const {
    std::ofstream(path) << width << ' ' << height << ' ' << maximised << ' '
                        << fullscreen << ' ' << x << ' ' << y << '\n';
  }

  // Once a frame.
  void track() {
    fullscreen = isFullscreen();
    maximised = !fullscreen && IsWindowMaximized();
    if (!fullscreen && !maximised && !IsWindowMinimized()) {
      width = GetScreenWidth();
      height = GetScreenHeight();
      const Vector2 at = GetWindowPosition();
      x = (int)at.x;
      y = (int)at.y;
    }
  }

  // The monitor that holds the top middle of the window - the part it is
  // dragged by - or -1 if that is off them all, as when one was unplugged.
  int monitorHolding() const {
    for (int m = 0; m < GetMonitorCount(); ++m) {
      const Vector2 at = GetMonitorPosition(m);
      const int cx = x + width / 2;
      if (cx >= at.x && cx < at.x + GetMonitorWidth(m) && y >= at.y &&
          y < at.y + GetMonitorHeight(m) - kTitleBar)
        return m;
    }
    return -1;
  }

  // Puts the open window into this state where it last was, or centred if that
  // is off screen, and no bigger than the monitor.
  void apply() const {
    const int last = monitorHolding();
    const int monitor = last >= 0 ? last : GetCurrentMonitor();
    const int mw = GetMonitorWidth(monitor), mh = GetMonitorHeight(monitor);
    const int w = std::min(width, mw), h = std::min(height, mh);
    const Vector2 at = GetMonitorPosition(monitor);
    SetWindowSize(w, h);
    if (last >= 0)
      SetWindowPosition(x, y);
    else
      SetWindowPosition((int)at.x + (mw - w) / 2,
                        (int)at.y + std::max(kTitleBar, (mh - h) / 2));
    if (fullscreen)
      toggleFullscreen();
    else if (maximised)
      MaximizeWindow();
  }
};
