#pragma once

#include <commctrl.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include "PluginInterface.h"

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "uxtheme.lib")

namespace DarkUi
{
    inline constexpr COLORREF Background = RGB(32, 32, 32);
    inline constexpr COLORREF Field = RGB(43, 43, 43);
    inline constexpr COLORREF Hover = RGB(57, 57, 57);
    inline constexpr COLORREF Border = RGB(89, 89, 89);
    inline constexpr COLORREF Text = RGB(241, 241, 241);
    inline constexpr COLORREF DisabledText = RGB(156, 156, 156);
    inline constexpr COLORREF Accent = RGB(138, 188, 240);

    inline bool Enabled(int build)
    {
        HIGHCONTRASTW contrast{};
        contrast.cbSize = sizeof(contrast);
        return build >= 18362
            && ::SystemParametersInfoW(SPI_GETHIGHCONTRAST, contrast.cbSize, &contrast, 0)
            && !(contrast.dwFlags & HCF_HIGHCONTRASTON);
    }

    inline bool SystemPrefersDark(int build)
    {
        if (!Enabled(build))
            return false;
        DWORD light = 1;
        DWORD bytes = sizeof(light);
        return ::RegGetValueW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &bytes) == ERROR_SUCCESS
            && light == 0;
    }

    inline HMODULE ThemeModule()
    {
        static const HMODULE module = ::GetModuleHandleW(L"uxtheme.dll");
        return module;
    }

    inline void EnableNativeMenus(int build)
    {
        if (build < 18362 || ThemeModule() == nullptr)
            return;

        // Windows 10 1903 changed ordinal 135 from a BOOL argument to PreferredAppMode.
        // Keep native menu semantics and make the optional entry points a no-op if unavailable.
        enum class AppMode { Default, AllowDark, ForceDark, ForceLight };
        using SetAppMode = AppMode (WINAPI*)(AppMode);
        using FlushMenuThemes = void (WINAPI*)();
        auto setMode = reinterpret_cast<SetAppMode>(::GetProcAddress(ThemeModule(), MAKEINTRESOURCEA(135)));
        auto flush = reinterpret_cast<FlushMenuThemes>(::GetProcAddress(ThemeModule(), MAKEINTRESOURCEA(136)));
        const AppMode mode = !Enabled(build) ? AppMode::Default
            : SystemPrefersDark(build) ? AppMode::ForceDark : AppMode::ForceLight;
        static AppMode applied = AppMode::Default;
        if (setMode != nullptr && mode != applied)
        {
            applied = mode;
            setMode(mode);
            if (flush != nullptr)
                flush();
        }
    }

    inline HBRUSH SurfaceBrush(bool field)
    {
        static const CBrush dialogBrush(Background);
        static const CBrush fieldBrush(Field);
        return static_cast<HBRUSH>((field ? fieldBrush : dialogBrush).GetSafeHandle());
    }

    inline bool IsClass(HWND window, const wchar_t* name)
    {
        wchar_t actual[128]{};
        ::GetClassNameW(window, actual, _countof(actual));
        return ::lstrcmpiW(actual, name) == 0;
    }

    inline int Scale(HWND window, int size)
    {
        using GetWindowDpi = UINT (WINAPI*)(HWND);
        static auto getDpi = reinterpret_cast<GetWindowDpi>(
            ::GetProcAddress(::GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
        const UINT dpi = getDpi == nullptr ? 96 : getDpi(window);
        return ::MulDiv(size, dpi == 0 ? 96 : dpi, 96);
    }

    inline BYTE TooltipCoverage(int x, int y, int width, int height, int radius)
    {
        const int edge_x = (std::min)(x, width - 1 - x);
        const int edge_y = (std::min)(y, height - 1 - y);
        if (edge_x >= radius || edge_y >= radius)
            return 255;

        // Sample the corner on a 4x4 grid, using integer subpixel coordinates.
        int covered = 0;
        const int limit = radius * 8;
        for (int dy = 1; dy < 8; dy += 2)
        {
            for (int dx = 1; dx < 8; dx += 2)
            {
                const int ox = limit - (edge_x * 8 + dx);
                const int oy = limit - (edge_y * 8 + dy);
                if (ox * ox + oy * oy <= limit * limit)
                    ++covered;
            }
        }
        return static_cast<BYTE>((covered * 255 + 8) / 16);
    }

    // The popup owns the most recent DIB until the next sample or destruction.
    inline LRESULT CALLBACK TooltipProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
        UINT_PTR id, DWORD_PTR data)
    {
        const auto image = reinterpret_cast<HBITMAP>(data);
        if (msg == WM_NCHITTEST) return HTTRANSPARENT;
        if (msg == WM_ERASEBKGND) return 1;
        if (msg == WM_PAINT)
        {
            PAINTSTRUCT ps{};
            HDC target = ::BeginPaint(hwnd, &ps);
            HDC source = ::CreateCompatibleDC(target);
            if (source)
            {
                HGDIOBJ old = ::SelectObject(source, image);
                RECT rc{};
                ::GetClientRect(hwnd, &rc);
                ::BitBlt(target, 0, 0, rc.right, rc.bottom, source, 0, 0, SRCCOPY);
                ::SelectObject(source, old);
                ::DeleteDC(source);
            }
            ::EndPaint(hwnd, &ps);
            return 0;
        }
        if (msg == WM_NCDESTROY)
        {
            ::RemoveWindowSubclass(hwnd, TooltipProc, id);
            ::DeleteObject(image);
        }
        return ::DefSubclassProc(hwnd, msg, wp, lp);
    }

    inline bool TooltipAcrylic(HWND popup, bool dark)
    {
        constexpr auto marker = L"TrafficMonitor.TooltipGlass";
        if (::IsWindowVisible(popup))
            return ::GetPropW(popup, marker) != nullptr;

        struct Policy { int state; DWORD flags, tint, animation; };
        struct Attribute { int id; void* data; SIZE_T size; };
        using SetAttribute = BOOL (WINAPI*)(HWND, Attribute*);
        static const auto set = reinterpret_cast<SetAttribute>(
            ::GetProcAddress(::GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute"));
        if (!set) return false;
        HIGHCONTRASTW hc{ sizeof(hc) };
        DWORD transparency = 1, bytes = sizeof(transparency);
        ::RegGetValueW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"EnableTransparency", RRF_RT_REG_DWORD, nullptr, &transparency, &bytes);
        const bool enabled = transparency && !::GetSystemMetrics(SM_REMOTESESSION)
            && ::SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0)
            && !(hc.dwFlags & HCF_HIGHCONTRASTON);
        // WCA_ACCENT_POLICY: acrylic blur behind the per-pixel text layer.
        Policy policy{ 4, 0, dark ? 0xAA191714u : 0xB8F7F7F7u, 0 };
        Attribute attr{ 19, &policy, sizeof(policy) };
        if (enabled && set(popup, &attr) &&
            ::SetPropW(popup, marker, reinterpret_cast<HANDLE>(static_cast<INT_PTR>(1))))
            return true;
        ::RemovePropW(popup, marker);
        policy = {};
        set(popup, &attr);
        return false;
    }

    inline bool PaintSmoothTooltip(HWND window, HWND popup, const RECT& taskbar,
        bool horizontal_taskbar, POINT anchor, const CString& text)
    {
        if (text.IsEmpty())
            return false;
        MONITORINFO monitor{ sizeof(MONITORINFO) };
        if (!::GetMonitorInfoW(::MonitorFromPoint(anchor, MONITOR_DEFAULTTONEAREST), &monitor))
            return false;
        const RECT& work = monitor.rcWork;
        const int horizontal_margin = Scale(window, 7);
        const int vertical_margin = Scale(window, 5);
        const int max_width = (std::min)(Scale(window, 600),
            static_cast<int>(work.right - work.left) - 2 * horizontal_margin);
        if (max_width <= 0 || work.bottom - work.top <= 2 * vertical_margin)
            return false;

        CDC memory;
        if (!memory.CreateCompatibleDC(nullptr))
            return false;
        const HDC dc = memory.GetSafeHdc();
        NONCLIENTMETRICSW metrics{ sizeof(NONCLIENTMETRICSW) };
        const UINT dpi = Scale(window, 96);
        using SystemParametersForDpi = BOOL (WINAPI*)(UINT, UINT, PVOID, UINT, UINT);
        static const auto parameters_for_dpi = reinterpret_cast<SystemParametersForDpi>(
            ::GetProcAddress(::GetModuleHandleW(L"user32.dll"), "SystemParametersInfoForDpi"));
        CFont font;
        if (parameters_for_dpi != nullptr
            && parameters_for_dpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, dpi))
            font.CreateFontIndirect(&metrics.lfStatusFont);
        const auto previous_font = ::SelectObject(dc,
            font.GetSafeHandle() != nullptr ? font.GetSafeHandle() : ::GetStockObject(DEFAULT_GUI_FONT));
        constexpr UINT format = DT_NOPREFIX | DT_WORDBREAK | DT_EXPANDTABS;
        RECT measured{ 0, 0, max_width, 0 };
        ::DrawTextW(dc, text.GetString(), text.GetLength(), &measured, format | DT_CALCRECT);
        const int width = (std::min)(static_cast<int>(measured.right), max_width) + 2 * horizontal_margin;
        const int height = (std::min)(measured.bottom + 2 * vertical_margin, work.bottom - work.top);
        if (measured.right <= 0 || measured.bottom <= 0)
        {
            if (previous_font != nullptr)
                ::SelectObject(dc, previous_font);
            return false;
        }
        if (previous_font != nullptr)
            ::SelectObject(dc, previous_font);

        BITMAPINFO bitmap_info{};
        bitmap_info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bitmap_info.bmiHeader.biWidth = width;
        bitmap_info.bmiHeader.biHeight = -height;
        bitmap_info.bmiHeader.biPlanes = 1;
        bitmap_info.bmiHeader.biBitCount = 32;
        bitmap_info.bmiHeader.biCompression = BI_RGB;
        void* bits{};
        const HBITMAP dib = ::CreateDIBSection(memory.GetSafeHdc(), &bitmap_info,
            DIB_RGB_COLORS, &bits, nullptr, 0);
        if (dib == nullptr)
            return false;

        CBitmap bitmap;
        bitmap.Attach(dib);
        CBitmap* previous = memory.SelectObject(&bitmap);
        if (previous == nullptr)
            return false;
        const RECT surface{ 0, 0, width, height };
        // Read the plugin's app theme once per hover, not on each sample.
        constexpr auto light_key = L"TrafficMonitor.TooltipLight";
        if (!::IsWindowVisible(popup))
        {
            DWORD light = 1, bytes = sizeof(light);
            ::RegGetValueW(HKEY_CURRENT_USER,
                L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &bytes);
            if (light)
                ::SetPropW(popup, light_key, reinterpret_cast<HANDLE>(static_cast<INT_PTR>(1)));
            else
                ::RemovePropW(popup, light_key);
        }
        const bool dark = !::GetPropW(popup, light_key);
        const bool native_frame = !(::GetWindowLongPtrW(popup, GWL_EXSTYLE) & WS_EX_LAYERED);
        if (native_frame && !::IsWindowVisible(popup))
        {
            const BOOL use_dark = dark;
            const int rounded = 2; // DWMWCP_ROUND
            const COLORREF border = dark ? RGB(68, 72, 74) : RGB(210, 210, 210);
            ::DwmSetWindowAttribute(popup, static_cast<DWMWINDOWATTRIBUTE>(20), &use_dark, sizeof(use_dark));
            ::DwmSetWindowAttribute(popup, static_cast<DWMWINDOWATTRIBUTE>(33), &rounded, sizeof(rounded));
            ::DwmSetWindowAttribute(popup, static_cast<DWMWINDOWATTRIBUTE>(34), &border, sizeof(border));
        }
        const bool glass = native_frame && TooltipAcrylic(popup, dark);
        // White on black gives a coverage mask, independent of the theme.
        const CBrush background(RGB(0, 0, 0));
        ::FillRect(dc, &surface, static_cast<HBRUSH>(background.GetSafeHandle()));

        RECT client{ horizontal_margin, vertical_margin, width - horizontal_margin, height - vertical_margin };
        const auto selected_font = ::SelectObject(dc,
            font.GetSafeHandle() != nullptr ? font.GetSafeHandle() : ::GetStockObject(DEFAULT_GUI_FONT));
        ::SetBkMode(dc, TRANSPARENT);
        ::SetTextColor(dc, RGB(255, 255, 255));
        ::DrawTextW(dc, text.GetString(), text.GetLength(), &client, format);
        if (selected_font != nullptr)
            ::SelectObject(dc, selected_font);
        ::GdiFlush();

        auto* pixels = static_cast<DWORD*>(bits);
        const int radius = (std::min)({ Scale(window, 8), width / 2, height / 2 });
        const int stroke = (std::max)(1, Scale(window, 1));
        // Premultiplied ARGB: match PopupAcrylic::Finish and Ink.
        const DWORD panel = glass ? (dark ? 0x44060707u : 0x33313131u)
                                  : (dark ? 0xff242424u : 0xfff7f7f7u);
        const DWORD ink = dark ? 0xffd7dadfu : 0xff1b1b1bu;
        const DWORD edge = dark ? 0xff44484au : 0xffd2d2d2u;
        for (int y = 0; y < height; ++y)
        {
            for (int x = 0; x < width; ++x)
            {
                DWORD& pixel = pixels[static_cast<size_t>(y) * width + x];
                const int dx = (std::min)(x, width - 1 - x);
                const int dy = (std::min)(y, height - 1 - y);
                if (!native_frame && (dx < stroke || dy < stroke || (dx < radius && dy < radius)))
                {
                    const DWORD outer = TooltipCoverage(x, y, width, height, radius);
                    const DWORD inner = dx < stroke || dy < stroke ? 0 :
                        TooltipCoverage(x - stroke, y - stroke, width - 2 * stroke,
                            height - 2 * stroke, radius - stroke);
                    // Inner and outer arcs are concentric. Only the ring is opaque.
                    pixel = 0;
                    for (int shift = 0; shift <= 24; shift += 8)
                        pixel |= (((((edge >> shift) & 255) * (outer - inner)
                            + ((panel >> shift) & 255) * inner + 127) / 255) << shift);
                    continue;
                }
                const DWORD mask = ((pixel & 255) + 2 * ((pixel >> 8) & 255)
                    + ((pixel >> 16) & 255) + 2) / 4;
                pixel = mask == 0 ? panel : ink;
                if (mask && mask < 255)
                {
                    pixel = 0;
                    for (int shift = 0; shift <= 24; shift += 8)
                        pixel |= (((((ink >> shift) & 255) * mask
                            + ((panel >> shift) & 255) * (255 - mask) + 127) / 255) << shift);
                }
            }
        }
        const int gap = Scale(window, 3);
        POINT destination{ anchor.x + gap, anchor.y + gap };
        const RECT& screen = monitor.rcMonitor;
        if (horizontal_taskbar)
        {
            const bool top = taskbar.top + taskbar.bottom < screen.top + screen.bottom;
            destination.y = top ? taskbar.bottom + gap : taskbar.top - height - gap;
        }
        else
        {
            const bool left = taskbar.left + taskbar.right < screen.left + screen.right;
            destination.x = left ? taskbar.right + gap : taskbar.left - width - gap;
        }
        destination.x = std::clamp(destination.x, work.left, work.right - width);
        destination.y = std::clamp(destination.y, work.top, work.bottom - height);
        if (native_frame)
        {
            memory.SelectObject(previous);
            DWORD_PTR old_image{};
            ::GetWindowSubclass(popup, TooltipProc, 1, &old_image);
            if (!::SetWindowSubclass(popup, TooltipProc, 1, reinterpret_cast<DWORD_PTR>(dib)))
                return false;
            bitmap.Detach();
            if (old_image)
                ::DeleteObject(reinterpret_cast<HBITMAP>(old_image));
            if (!::SetWindowPos(popup, nullptr, destination.x, destination.y, width, height,
                SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOREDRAW))
                return false;
            return ::RedrawWindow(popup, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_NOERASE) != FALSE;
        }

        // Windows 10: keep the original per-pixel rounded mask over an opaque panel.
        SIZE size{ width, height };
        POINT source{};
        BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        const bool painted = ::UpdateLayeredWindow(popup, nullptr, &destination, &size,
            memory.GetSafeHdc(), &source, 0, &blend, ULW_ALPHA) != FALSE;
        memory.SelectObject(previous);
        return painted;
    }

    inline void PaintTabs(HWND window, HDC dc, const RECT& bounds)
    {
        ::FillRect(dc, &bounds, SurfaceBrush(false));
        const int selected = TabCtrl_GetCurSel(window);
        const HIMAGELIST images = TabCtrl_GetImageList(window);
        for (int index = 0; index < TabCtrl_GetItemCount(window); ++index)
        {
            RECT tab{};
            wchar_t label[256]{};
            TCITEMW item{};
            item.mask = TCIF_TEXT | TCIF_IMAGE;
            item.pszText = label;
            item.cchTextMax = _countof(label);
            if (!TabCtrl_GetItemRect(window, index, &tab) || !TabCtrl_GetItem(window, index, &item))
                continue;

            if (index == selected)
            {
                ::FillRect(dc, &tab, SurfaceBrush(true));
                RECT indicator{ tab.left, tab.bottom - Scale(window, 2), tab.right, tab.bottom };
                const CBrush accent(Accent);
                ::FillRect(dc, &indicator, static_cast<HBRUSH>(accent.GetSafeHandle()));
            }
            tab.left += Scale(window, 8);
            int width{}, height{};
            if (images != nullptr && item.iImage >= 0 && ::ImageList_GetIconSize(images, &width, &height))
            {
                ::ImageList_Draw(images, item.iImage, dc, tab.left, (tab.top + tab.bottom - height) / 2, ILD_TRANSPARENT);
                tab.left += width + Scale(window, 5);
            }
            ::DrawTextW(dc, label, -1, &tab, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        }
    }

    inline void PaintButton(HWND window, HDC dc, RECT bounds)
    {
        wchar_t label[512]{};
        ::GetWindowTextW(window, label, _countof(label));
        const DWORD style = static_cast<DWORD>(::GetWindowLongPtrW(window, GWL_STYLE));
        const DWORD type = style & BS_TYPEMASK;
        const DWORD state = static_cast<DWORD>(::SendMessageW(window, BM_GETSTATE, 0, 0));
        const bool enabled = ::IsWindowEnabled(window) != FALSE;
        const bool focused = ::GetFocus() == window;
        const bool hidePrefix = (::SendMessageW(window, WM_QUERYUISTATE, 0, 0) & UISF_HIDEACCEL) != 0;
        const UINT prefix = hidePrefix ? DT_HIDEPREFIX : 0;
        ::SetTextColor(dc, enabled ? Text : DisabledText);
        const CBrush border(focused || type == BS_DEFPUSHBUTTON ? Accent : Border);
        const HBRUSH borderHandle = static_cast<HBRUSH>(border.GetSafeHandle());
        const int inset = Scale(window, 7);
        if (type == BS_GROUPBOX)
        {
            RECT caption{ bounds.left + inset, bounds.top, bounds.right - inset, bounds.bottom };
            ::DrawTextW(dc, label, -1, &caption, DT_SINGLELINE | DT_CALCRECT | prefix);
            bounds.top += (caption.bottom - caption.top) / 2;
            ::FrameRect(dc, &bounds, borderHandle);
            if (*label != L'\0')
            {
                ::InflateRect(&caption, Scale(window, 3), 0);
                ::FillRect(dc, &caption, SurfaceBrush(false));
                ::InflateRect(&caption, -Scale(window, 3), 0);
                ::DrawTextW(dc, label, -1, &caption, DT_SINGLELINE | prefix);
            }
            return;
        }

        if (type == BS_PUSHBUTTON || type == BS_DEFPUSHBUTTON)
        {
            const CBrush hot(Hover);
            ::FillRect(dc, &bounds, (state & (BST_PUSHED | BST_HOT)) != 0
                ? static_cast<HBRUSH>(hot.GetSafeHandle()) : SurfaceBrush(true));
            ::FrameRect(dc, &bounds, borderHandle);
            if (const auto icon = reinterpret_cast<HICON>(::SendMessageW(window, BM_GETIMAGE, IMAGE_ICON, 0)))
            {
                const int iconSize = Scale(window, 16);
                ::DrawIconEx(dc, bounds.left + inset, (bounds.top + bounds.bottom - iconSize) / 2,
                    icon, iconSize, iconSize, 0, nullptr, DI_NORMAL);
                bounds.left += iconSize + inset;
            }
            ::DrawTextW(dc, label, -1, &bounds, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | prefix);
            return;
        }

        ::FillRect(dc, &bounds, SurfaceBrush(false));
        const int size = Scale(window, 15);
        RECT box{ bounds.left, (bounds.top + bounds.bottom - size) / 2, bounds.left + size, 0 };
        box.bottom = box.top + size;
        const bool checked = (state & BST_CHECKED) != 0;
        if (type == BS_RADIOBUTTON || type == BS_AUTORADIOBUTTON)
        {
            const CPen pen(PS_SOLID, Scale(window, 1), checked ? Accent : Border);
            ::SelectObject(dc, pen.GetSafeHandle());
            ::SelectObject(dc, SurfaceBrush(true));
            ::Ellipse(dc, box.left, box.top, box.right, box.bottom);
            if (checked)
            {
                const CBrush dot(Accent);
                ::SelectObject(dc, dot.GetSafeHandle());
                ::InflateRect(&box, -Scale(window, 4), -Scale(window, 4));
                ::Ellipse(dc, box.left, box.top, box.right, box.bottom);
                ::SelectObject(dc, SurfaceBrush(true));
            }
            ::SelectObject(dc, ::GetStockObject(BLACK_PEN));
        }
        else
        {
            ::FillRect(dc, &box, SurfaceBrush(true));
            ::FrameRect(dc, &box, borderHandle);
            if (state & (BST_CHECKED | BST_INDETERMINATE))
            {
                ::SetTextColor(dc, enabled ? Accent : DisabledText);
                ::DrawTextW(dc, checked ? L"\u2713" : L"\u2212", -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                ::SetTextColor(dc, enabled ? Text : DisabledText);
            }
        }
        bounds.left += size + Scale(window, 5);
        ::DrawTextW(dc, label, -1, &bounds, DT_SINGLELINE | DT_VCENTER | prefix);
        if (focused && !(::SendMessageW(window, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS))
            ::DrawFocusRect(dc, &bounds);
    }

    enum class SettingsPaint : DWORD_PTR { Native, Tab, Button, Dialog, ListView };

    inline LRESULT CALLBACK SettingsSubclass(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
        UINT_PTR id, DWORD_PTR data)
    {
        const auto control = static_cast<SettingsPaint>(data);
        const bool custom_control = control == SettingsPaint::Tab || control == SettingsPaint::Button;
        if (message == WM_NCDESTROY)
            ::RemoveWindowSubclass(window, SettingsSubclass, id);

        if (message == WM_NOTIFY && control == SettingsPaint::ListView)
        {
            const auto* notification = reinterpret_cast<const NMHDR*>(lParam);
            if (notification->code == NM_CUSTOMDRAW && notification->hwndFrom == ListView_GetHeader(window))
            {
                const auto* draw = reinterpret_cast<const NMCUSTOMDRAW*>(notification);
                if (draw->dwDrawStage == CDDS_PREPAINT)
                    return CDRF_NOTIFYITEMDRAW;
                if (draw->dwDrawStage == CDDS_ITEMPREPAINT)
                    ::SetTextColor(draw->hdc, Text);
            }
        }

        if (message == WM_CTLCOLORDLG)
            return reinterpret_cast<LRESULT>(SurfaceBrush(false));
        if (message == WM_CTLCOLORSTATIC || message == WM_CTLCOLOREDIT || message == WM_CTLCOLORLISTBOX)
        {
            const auto dc = reinterpret_cast<HDC>(wParam);
            const auto child = reinterpret_cast<HWND>(lParam);
            const bool field = message != WM_CTLCOLORSTATIC || IsClass(child, L"Edit");
            ::SetTextColor(dc, ::IsWindowEnabled(child) ? Text : DisabledText);
            ::SetBkColor(dc, field ? Field : Background);
            ::SetBkMode(dc, field ? OPAQUE : TRANSPARENT);
            return reinterpret_cast<LRESULT>(SurfaceBrush(field));
        }
        if (message == WM_ERASEBKGND && custom_control)
            return TRUE;
        if (message == WM_ERASEBKGND && control == SettingsPaint::Dialog)
        {
            RECT bounds{};
            ::GetClientRect(window, &bounds);
            ::FillRect(reinterpret_cast<HDC>(wParam), &bounds, SurfaceBrush(false));
            return TRUE;
        }
        if (message == WM_PAINT && custom_control)
        {
            PAINTSTRUCT paint{};
            const HDC dc = ::BeginPaint(window, &paint);
            const int saved = ::SaveDC(dc);
            const auto font = reinterpret_cast<HFONT>(::SendMessageW(window, WM_GETFONT, 0, 0));
            if (font != nullptr)
                ::SelectObject(dc, font);
            ::SetBkMode(dc, TRANSPARENT);
            ::SetTextColor(dc, Text);
            RECT bounds{};
            ::GetClientRect(window, &bounds);
            if (control == SettingsPaint::Tab)
                PaintTabs(window, dc, bounds);
            else
                PaintButton(window, dc, bounds);
            ::RestoreDC(dc, saved);
            ::EndPaint(window, &paint);
            return 0;
        }
        return ::DefSubclassProc(window, message, wParam, lParam);
    }

    inline bool IsDarkSettingsWindow(HWND window)
    {
        DWORD_PTR data{};
        return ::GetWindowSubclass(window, SettingsSubclass, 1, &data)
            && data == static_cast<DWORD_PTR>(SettingsPaint::Dialog);
    }

    inline void ThemeSettingsWindow(HWND window, bool root, bool dark)
    {
        using AllowDarkForWindow = BOOL (WINAPI*)(HWND, BOOL);
        static const auto allowDark = ThemeModule() == nullptr ? nullptr : reinterpret_cast<AllowDarkForWindow>(
            ::GetProcAddress(ThemeModule(), MAKEINTRESOURCEA(133)));
        if (allowDark != nullptr)
            allowDark(window, dark);

        const bool combo = IsClass(window, L"ComboBox");
        const wchar_t* theme = L"DarkMode_Explorer";
        if (combo || IsClass(window, L"Edit"))
            theme = L"DarkMode_CFD";
        else if (IsClass(window, WC_HEADERW))
            theme = L"DarkMode_ItemsView";
        ::SetWindowTheme(window, dark ? theme : nullptr, nullptr);
        const auto style = ::GetWindowLongPtrW(window, GWL_STYLE);
        const bool list_view = IsClass(window, WC_LISTVIEWW);
        const bool tab = IsClass(window, WC_TABCONTROLW);
        const bool button = IsClass(window, L"Button") && (style & BS_TYPEMASK) != BS_OWNERDRAW
            && !(style & BS_BITMAP);
        const bool dialog = root || IsClass(window, L"#32770");
        auto paint = SettingsPaint::Native;
        if (tab)
        {
            paint = SettingsPaint::Tab;
            if (dark)
                ::SetWindowLongPtrW(window, GWL_STYLE, style | WS_CLIPCHILDREN | WS_CLIPSIBLINGS);
        }
        else if (button)
            paint = SettingsPaint::Button;
        else if (dialog)
            paint = SettingsPaint::Dialog;
        else if (list_view)
            paint = SettingsPaint::ListView;
        if (!dark)
            ::RemoveWindowSubclass(window, SettingsSubclass, 1);
        else if (paint != SettingsPaint::Native || combo)
            ::SetWindowSubclass(window, SettingsSubclass, 1, static_cast<DWORD_PTR>(paint));
        if (IsClass(window, WC_TREEVIEWW))
        {
            TreeView_SetBkColor(window, dark ? Field : CLR_DEFAULT);
            TreeView_SetTextColor(window, dark ? Text : CLR_DEFAULT);
            TreeView_SetLineColor(window, dark ? Border : CLR_DEFAULT);
        }
        if (list_view)
        {
            ListView_SetBkColor(window, dark ? Field : ::GetSysColor(COLOR_WINDOW));
            ListView_SetTextBkColor(window, CLR_NONE);
            ListView_SetTextColor(window, dark ? Text : ::GetSysColor(COLOR_WINDOWTEXT));
        }
        if (combo)
        {
            COMBOBOXINFO info{};
            info.cbSize = sizeof(info);
            if (::GetComboBoxInfo(window, &info) && info.hwndList != nullptr)
            {
                if (allowDark != nullptr)
                    allowDark(info.hwndList, dark);
                ::SetWindowTheme(info.hwndList, dark ? L"DarkMode_Explorer" : nullptr, nullptr);
            }
        }
    }

    inline BOOL CALLBACK ThemeSettingsChild(HWND window, LPARAM dark)
    {
        ThemeSettingsWindow(window, false, dark != 0);
        return TRUE;
    }

    inline void ApplySettingsColors(HWND window, int build, BOOL dark)
    {
        // Attribute 20 is DWMWA_USE_IMMERSIVE_DARK_MODE in current SDKs.
        if (FAILED(::DwmSetWindowAttribute(window, 20, &dark, sizeof(dark))))
            ::DwmSetWindowAttribute(window, 19, &dark, sizeof(dark));
        if (build >= 22000)
        {
            constexpr COLORREF system_default = 0xffffffff;
            const COLORREF caption = dark ? Background : system_default;
            const COLORREF ink = dark ? Text : system_default;
            ::DwmSetWindowAttribute(window, 35, &caption, sizeof(caption));
            ::DwmSetWindowAttribute(window, 36, &ink, sizeof(ink));
        }
        ThemeSettingsWindow(window, true, dark != FALSE);
        ::EnumChildWindows(window, ThemeSettingsChild, dark);
        ::RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
    }

    inline void ApplyToSettings(HWND window, int build)
    {
        if (Enabled(build))
            ApplySettingsColors(window, build, TRUE);
    }

    inline LRESULT CALLBACK AdaptiveSettingsSubclass(HWND window, UINT message, WPARAM wp, LPARAM lp,
        UINT_PTR id, DWORD_PTR data)
    {
        if (message == WM_NCDESTROY)
            ::RemoveWindowSubclass(window, AdaptiveSettingsSubclass, id);
        if (message == WM_SETTINGCHANGE || message == WM_SYSCOLORCHANGE)
        {
            const int build = static_cast<int>(data >> 1);
            const bool dark = SystemPrefersDark(build);
            if (dark != ((data & 1) != 0))
            {
                ::SetWindowSubclass(window, AdaptiveSettingsSubclass, id,
                    (static_cast<DWORD_PTR>(build) << 1) | dark);
                ApplySettingsColors(window, build, dark);
            }
        }
        return ::DefSubclassProc(window, message, wp, lp);
    }

    inline void ApplyAdaptiveSettings(HWND window, int build)
    {
        if (build < 18362)
            return;
        const bool dark = SystemPrefersDark(build);
        ::SetWindowSubclass(window, AdaptiveSettingsSubclass, 2,
            (static_cast<DWORD_PTR>(build) << 1) | dark);
        if (dark)
            ApplySettingsColors(window, build, TRUE);
    }

    class PluginSettingsTheme
    {
    public:
        PluginSettingsTheme(HWND owner, int build, bool power_mon) : m_owner(owner), m_build(build)
        {
            if (m_owner != nullptr && Enabled(build) && s_current == nullptr)
            {
                // MFC can normalize PowerMon's dialog owner when the taskbar is embedded in Explorer.
                // Observe activation during PowerMon's options call instead of requiring the caller as owner.
                const int hook_type = power_mon ? WH_CBT : WH_CALLWNDPROCRET;
                const HOOKPROC callback = power_mon ? OnPowerMonActivated : OnWindowInitialized;
                m_hook = ::SetWindowsHookExW(hook_type, callback, nullptr, ::GetCurrentThreadId());
                if (m_hook != nullptr)
                    s_current = this;
            }
        }

        ~PluginSettingsTheme()
        {
            if (m_hook != nullptr)
            {
                s_current = nullptr;
                ::UnhookWindowsHookEx(m_hook);
            }
        }

        PluginSettingsTheme(const PluginSettingsTheme&) = delete;
        PluginSettingsTheme& operator=(const PluginSettingsTheme&) = delete;

    private:
        static bool IsPluginSettings(HWND window, UINT message)
        {
            return message == WM_CREATE && (IsClass(window, L"TrafficMonitor.AudioMonitor.OptionsWindow")
                || IsClass(window, L"CodexUsageOptionsWindow"));
        }

        static LRESULT CALLBACK OnPowerMonActivated(int code, WPARAM wParam, LPARAM lParam)
        {
            const LRESULT next = ::CallNextHookEx(nullptr, code, wParam, lParam);
            auto* scope = s_current;
            if (code != HCBT_ACTIVATE || next != 0 || scope == nullptr || scope->m_applied)
                return next;

            const auto window = reinterpret_cast<HWND>(wParam);
            wchar_t title[64]{};
            ::GetWindowTextW(window, title, _countof(title));
            const bool options_title = ::lstrcmpW(title, L"PowerMon 设置") == 0
                || ::lstrcmpW(title, L"PowerMon Settings") == 0;
            if (options_title && ::FindWindowExW(window, nullptr, WC_TABCONTROLW, nullptr) != nullptr)
            {
                scope->m_applied = true;
                ApplyToSettings(window, scope->m_build);
            }
            return next;
        }

        static LRESULT CALLBACK OnWindowInitialized(int code, WPARAM wParam, LPARAM lParam)
        {
            auto* scope = s_current;
            if (code == HC_ACTION && scope != nullptr && !scope->m_applied)
            {
                const auto& message = *reinterpret_cast<const CWPRETSTRUCT*>(lParam);
                if (IsPluginSettings(message.hwnd, message.message))
                {
                    const HWND owner = ::GetWindow(message.hwnd, GW_OWNER);
                    if (owner == scope->m_owner || owner == ::GetAncestor(scope->m_owner, GA_ROOT))
                    {
                        scope->m_applied = true;
                        ApplyToSettings(message.hwnd, scope->m_build);
                    }
                }
            }
            return ::CallNextHookEx(nullptr, code, wParam, lParam);
        }

        inline static thread_local PluginSettingsTheme* s_current{};
        HWND m_owner{};
        int m_build{};
        HHOOK m_hook{};
        bool m_applied{};
    };

    inline ITMPlugin::OptionReturn ShowPluginOptions(ITMPlugin& plugin, HWND owner, int build)
    {
        const wchar_t* url = plugin.GetInfo(ITMPlugin::TMI_URL);
        const bool power_mon = url != nullptr
            && ::lstrcmpiW(url, L"https://github.com/jiaxixixixi/Trafficmonitor_PowerMon") == 0;
        const PluginSettingsTheme theme(owner, build, power_mon);
        return plugin.ShowOptionsDialog(owner);
    }
}
