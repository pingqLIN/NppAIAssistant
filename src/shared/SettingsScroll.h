#pragma once

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <algorithm>
#include <initializer_list>
#include <vector>

// Scroll the complete resource layout, including the action buttons. Keep
// absolute child positions: ScrollWindowEx can strand partly clipped children.
class SettingsScroll {
public:
  ~SettingsScroll() {
    for (const auto &child : children_)
      if (::IsWindow(child.window)) ::RemoveWindowSubclass(child.window, childProc, 1);
  }

  void initialize(HWND dialog, std::initializer_list<int> stretch = {},
                  std::initializer_list<int> moveTail = {}) {
    if (ready_) {
      fitAndReflow(dialog);
      return;
    }
    sourceDpi_ = dpiFor(dialog);
    responsive_ = stretch.size() != 0 || moveTail.size() != 0;
    RECT compact{0, 0, 0, 155};
    ::MapDialogRect(dialog, &compact);
    maxShrink_ = compact.bottom;
    RECT client{};
    ::GetClientRect(dialog, &client);
    width_ = client.right;
    height_ = client.bottom;
    RECT padding{0, 0, 6, 6};
    ::MapDialogRect(dialog, &padding);
    for (HWND child = ::GetWindow(dialog, GW_CHILD); child;
         child = ::GetWindow(child, GW_HWNDNEXT)) {
      RECT rect{};
      ::GetWindowRect(child, &rect);
      ::MapWindowPoints(HWND_DESKTOP, dialog,
                        reinterpret_cast<POINT *>(&rect), 2);
      const int id = ::GetDlgCtrlID(child);
      const bool grows = std::find(stretch.begin(), stretch.end(), id) != stretch.end();
      const bool tails = std::find(moveTail.begin(), moveTail.end(), id) != moveTail.end();
      int dropHeight = 0;
      wchar_t cls[26]{};
      ::GetClassNameW(child, cls, 26);
      if (responsive_ && lstrcmpiW(cls, L"ComboBox") == 0) {
        RECT drop{};
        if (::SendMessageW(child, CB_GETDROPPEDCONTROLRECT, 0,
                           reinterpret_cast<LPARAM>(&drop)))
          dropHeight = drop.bottom - drop.top;
      }
      children_.push_back({child, rect, grows, tails, dropHeight});
      width_ = std::max(width_, static_cast<int>(rect.right + padding.right));
      height_ = std::max(height_, static_cast<int>(rect.bottom + padding.bottom));
      ::SetWindowSubclass(child, childProc, 1,
                          reinterpret_cast<DWORD_PTR>(this));
    }
    ready_ = true;
    fitAndReflow(dialog);
  }

  void fitAndReflow(HWND dialog) {
    MONITORINFO monitor{sizeof(monitor)};
    RECT window{};
    ::GetWindowRect(dialog, &window);
    if (::GetMonitorInfoW(::MonitorFromWindow(dialog, MONITOR_DEFAULTTONEAREST),
                           &monitor)) {
      const RECT &area = monitor.rcWork;
      const int width = std::min(window.right - window.left, area.right - area.left);
      const int height = std::min(window.bottom - window.top, area.bottom - area.top);
      ::SetWindowPos(dialog, nullptr,
          std::clamp(window.left, area.left, area.right - width),
          std::clamp(window.top, area.top, area.bottom - height), width, height,
          SWP_NOZORDER | SWP_NOACTIVATE);
    }
    scrollTo(dialog, x_, y_);
  }

  void scrollTo(HWND dialog, int x, int y) {
    if (!ready_ || updating_) return;
    updating_ = true;
    const int dpi = dpiFor(dialog);
    const auto scale = [this, dpi](int value) {
      return ::MulDiv(value, dpi, sourceDpi_);
    };
    const int naturalWidth = std::max(1, scale(width_));
    const int naturalHeight = std::max(1, scale(height_));
    int layoutWidth = naturalWidth, flex = 0;
    // Start from the scrollbar-free area to avoid keeping a bar merely
    // because the other existing bar consumes a few pixels.
    RECT initial{};
    ::GetClientRect(dialog, &initial);
    if (responsive_ && (initial.right != lastWidth_ ||
                        initial.bottom != lastHeight_ || dpi != lastDpi_))
      ::ShowScrollBar(dialog, SB_BOTH, FALSE);
    for (int pass = 0; pass < 3; ++pass) {
      RECT client{};
      ::GetClientRect(dialog, &client);
      if (responsive_) {
        layoutWidth = std::clamp(static_cast<int>(client.right),
            ::MulDiv(naturalWidth, 90, 100), naturalWidth + scale(320));
        flex = std::clamp(static_cast<int>(client.bottom) - naturalHeight,
                          -scale(maxShrink_), scale(maxShrink_));
      }
      SCROLLINFO horizontal{sizeof(horizontal), SIF_RANGE | SIF_PAGE | SIF_POS,
          0, layoutWidth - 1, static_cast<UINT>(client.right), x};
      SCROLLINFO vertical{sizeof(vertical), SIF_RANGE | SIF_PAGE | SIF_POS,
          0, naturalHeight + flex - 1, static_cast<UINT>(client.bottom), y};
      ::SetScrollInfo(dialog, SB_HORZ, &horizontal, TRUE);
      ::SetScrollInfo(dialog, SB_VERT, &vertical, TRUE);
      if (responsive_) {
        ::ShowScrollBar(dialog, SB_HORZ, layoutWidth > client.right);
        ::ShowScrollBar(dialog, SB_VERT, naturalHeight + flex > client.bottom);
      }
      RECT after{};
      ::GetClientRect(dialog, &after);
      if (after.right == client.right && after.bottom == client.bottom) break;
    }
    ::GetClientRect(dialog, &initial);
    lastWidth_ = initial.right;
    lastHeight_ = initial.bottom;
    lastDpi_ = dpi;
    x_ = ::GetScrollPos(dialog, SB_HORZ);
    y_ = ::GetScrollPos(dialog, SB_VERT);
    const auto scaleX = [&](int value) {
      return ::MulDiv(scale(value), layoutWidth, naturalWidth);
    };
    HDWP batch = ::BeginDeferWindowPos(static_cast<int>(children_.size()));
    const auto place = [&](const Child &child, HDWP group) {
      const auto &r = child.rect;
      const int left = scaleX(r.left) - x_;
      const int top = scale(r.top) + (child.moves ? flex : 0) - y_;
      const int width = std::max(1, scaleX(r.right) - scaleX(r.left));
      const int height = std::max(1, scale(child.dropHeight > 0
          ? child.dropHeight : r.bottom - r.top) + (child.stretches ? flex : 0));
      const UINT flags = SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS |
                         (responsive_ ? 0 : SWP_NOSIZE);
      if (group)
        return ::DeferWindowPos(group, child.window, nullptr,
                               left, top, width, height, flags);
      ::SetWindowPos(child.window, nullptr, left, top, width, height, flags);
      return static_cast<HDWP>(nullptr);
    };
    if (batch) {
      for (const auto &child : children_) {
        batch = place(child, batch);
        if (!batch) break;
      }
    }
    if (!batch || !::EndDeferWindowPos(batch))
      for (const auto &child : children_) place(child, nullptr);
    ::RedrawWindow(dialog, nullptr, nullptr,
                   RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    updating_ = false;
  }

  bool handleMessage(HWND dialog, UINT message, WPARAM wp, LPARAM lp) {
    if (!ready_) return false;
    if (message == WM_SIZE) {
      scrollTo(dialog, x_, y_);
      return false;
    }
    if ((message == WM_VSCROLL || message == WM_HSCROLL) && lp == 0) {
      const bool vertical = message == WM_VSCROLL;
      SCROLLINFO info{sizeof(info), SIF_ALL};
      ::GetScrollInfo(dialog, vertical ? SB_VERT : SB_HORZ, &info);
      int position = info.nPos;
      switch (LOWORD(wp)) {
      case SB_LINEUP: position -= lineSize(dialog); break;
      case SB_LINEDOWN: position += lineSize(dialog); break;
      case SB_PAGEUP: position -= info.nPage; break;
      case SB_PAGEDOWN: position += info.nPage; break;
      case SB_TOP: position = info.nMin; break;
      case SB_BOTTOM: position = info.nMax; break;
      case SB_THUMBPOSITION:
      case SB_THUMBTRACK: position = info.nTrackPos; break;
      default: return true;
      }
      scrollTo(dialog, vertical ? x_ : position, vertical ? position : y_);
      return true;
    }
    if (message == WM_MOUSEWHEEL) {
      UINT lines = 3;
      ::SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
      wheelRemainder_ += GET_WHEEL_DELTA_WPARAM(wp);
      const int steps = wheelRemainder_ / WHEEL_DELTA;
      wheelRemainder_ %= WHEEL_DELTA;
      RECT client{};
      ::GetClientRect(dialog, &client);
      const int distance = lines == WHEEL_PAGESCROLL ? client.bottom
          : static_cast<int>(std::min(lines, 100u)) * lineSize(dialog);
      scrollTo(dialog, x_, y_ - steps * distance);
      return true;
    }
    return false;
  }

private:
  struct Child {
    HWND window;
    RECT rect;
    bool stretches, moves;
    int dropHeight;
  };
  std::vector<Child> children_;
  int width_ = 0, height_ = 0, x_ = 0, y_ = 0, wheelRemainder_ = 0;
  int sourceDpi_ = 96, maxShrink_ = 0;
  int lastWidth_ = -1, lastHeight_ = -1, lastDpi_ = 0;
  bool ready_ = false, updating_ = false, responsive_ = false;

  static int dpiFor(HWND dialog) {
    return std::max(96, static_cast<int>(::GetDpiForWindow(dialog)));
  }

  static int lineSize(HWND dialog) {
    RECT units{0, 0, 0, 12};
    ::MapDialogRect(dialog, &units);
    return std::max(1L, units.bottom);
  }

  void reveal(HWND dialog, HWND control) {
    RECT rect{}, client{};
    ::GetWindowRect(control, &rect);
    ::MapWindowPoints(HWND_DESKTOP, dialog, reinterpret_cast<POINT *>(&rect), 2);
    ::GetClientRect(dialog, &client);
    wchar_t className[32]{};
    ::GetClassNameW(control, className, 32);
    if (lstrcmpiW(className, WC_TABCONTROLW) == 0)
      rect.bottom = std::min(rect.bottom, rect.top + 2 * lineSize(dialog));
    const int dx = rect.left < 0 || rect.right - rect.left > client.right
        ? rect.left : std::max(0L, rect.right - client.right);
    const int dy = rect.top < 0 || rect.bottom - rect.top > client.bottom
        ? rect.top : std::max(0L, rect.bottom - client.bottom);
    if (dx || dy) scrollTo(dialog, x_ + dx, y_ + dy);
  }

  static LRESULT CALLBACK childProc(HWND child, UINT message, WPARAM wp,
                                    LPARAM lp, UINT_PTR id, DWORD_PTR data) {
    auto *scroll = reinterpret_cast<SettingsScroll *>(data);
    const HWND dialog = ::GetParent(child);
    if (message == WM_NCDESTROY) {
      ::RemoveWindowSubclass(child, childProc, id);
      return ::DefSubclassProc(child, message, wp, lp);
    }
    if (message == WM_MOUSEWHEEL) {
      wchar_t className[32]{};
      ::GetClassNameW(child, className, 32);
      // Editors and open dropdowns own their scrolling; other controls scroll
      // the settings page without accidentally changing the selected option.
      const bool editor = lstrcmpiW(className, L"Edit") == 0 &&
          (::GetWindowLongPtrW(child, GWL_STYLE) & ES_MULTILINE);
      const bool dropdown = lstrcmpiW(className, L"ComboBox") == 0 &&
          ::SendMessageW(child, CB_GETDROPPEDSTATE, 0, 0);
      if (!editor && !dropdown) {
        ::SendMessageW(dialog, message, wp, lp);
        return 0;
      }
    }
    const LRESULT result = ::DefSubclassProc(child, message, wp, lp);
    if (message == WM_SETFOCUS) scroll->reveal(dialog, child);
    return result;
  }
};
