#include "stdafx.h"
#include "TaskbarToggleWindows.h"

#include <windows.h>
#include <shellapi.h>

namespace taskbar {
namespace {

constexpr wchar_t kAdvanced[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced";
constexpr wchar_t kLocation[] = L"TaskbarLocation";
// Internal Settings -> Explorer protocol, verified on Windows 11 26H2 26300.9550.
// This is not a documented SDK API; never use it on the legacy taskbar.
constexpr UINT kSettingsTaskbarMessage = 0x5CA;
constexpr WPARAM kSetLocationCommand = 6;
// TrayUI routes this to ImmersiveTray::NotifyTrayStuckPlaceChanged, then
// updates taskbar content. wParam is the ABE_* edge, lParam an HMONITOR.
// Verified against Taskbar.dll 26300.9550 and live Shell flyout behavior.
constexpr UINT kShellEdgeChangedMessage = 0x5C3;
constexpr UINT kSendTimeoutMs = 500;
constexpr UINT kBroadcastTimeoutMs = 100;

class WindowsBackend final : public Backend {
public:
    ~WindowsBackend() override {
        if (key_) {
            RegCloseKey(key_);
        }
    }

    bool ReadState(State& state) override {
        using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
        const auto ntdll = GetModuleHandleW(L"ntdll.dll");
        const auto getVersion = reinterpret_cast<RtlGetVersionFn>(
            ntdll ? GetProcAddress(ntdll, "RtlGetVersion") : nullptr);
        OSVERSIONINFOW version{};
        version.dwOSVersionInfoSize = sizeof(version);
        if (!getVersion || getVersion(&version) != 0 ||
            version.dwMajorVersion != 10 || version.dwBuildNumber < 26100) {
            return false;
        }
        // Feature detection matters more than the marketing version/build.
        // Do not create TaskbarLocation or alter StuckRects3 on older systems.
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kAdvanced, 0,
                          KEY_QUERY_VALUE | KEY_SET_VALUE, &key_) != ERROR_SUCCESS ||
            !ReadStoredEdge(state.storedEdge)) {
            return false;
        }
        tray_ = FindWindowW(L"Shell_TrayWnd", nullptr);
        const HWND shell = GetShellWindow();
        DWORD trayPid{}, shellPid{};
        GetWindowThreadProcessId(tray_, &trayPid);
        GetWindowThreadProcessId(shell, &shellPid);
        if (!tray_ || !shell || !trayPid || trayPid != shellPid) {
            return false;
        }
        return ReadActualEdge(state.actualEdge);
    }

    bool ReadStoredEdge(unsigned& edge) override {
        DWORD value{}, size = sizeof(value);
        if (!key_ || RegGetValueW(key_, nullptr, kLocation, RRF_RT_REG_DWORD,
                                  nullptr, &value, &size) != ERROR_SUCCESS ||
            value > ABE_BOTTOM) {
            return false;
        }
        edge = value;
        return true;
    }

    bool WriteStoredEdge(unsigned edge) override {
        const DWORD value = edge;
        return key_ && RegSetValueExW(key_, kLocation, 0, REG_DWORD,
                                     reinterpret_cast<const BYTE*>(&value),
                                     sizeof(value)) == ERROR_SUCCESS;
    }

    bool ApplyEdge(unsigned edge) override {
        DWORD_PTR result{};
        if (!IsWindow(tray_) ||
            !SendMessageTimeoutW(tray_, kSettingsTaskbarMessage, kSetLocationCommand,
                                 edge, SMTO_ABORTIFHUNG | SMTO_ERRORONEXIT,
                                 kSendTimeoutMs, &result)) {
            return false;
        }
        return true;
    }

    bool WaitForEdge(unsigned edge) override {
        // Do not trust the undocumented message's return value as success.
        for (int attempt = 0; attempt < 40; ++attempt) {
            unsigned actual{};
            if (ReadActualEdge(actual) && actual == edge) {
                // Position readback alone does not prove that the immersive
                // Shell has updated its flyout anchors. Publish the edge only
                // after Explorer has applied it, to the primary taskbar alone.
                const HMONITOR monitor = MonitorFromWindow(tray_, MONITOR_DEFAULTTONEAREST);
                DWORD_PTR shellResult{};
                if (!monitor || !IsWindow(tray_) ||
                    !SendMessageTimeoutW(tray_, kShellEdgeChangedMessage, edge,
                                         reinterpret_cast<LPARAM>(monitor),
                                         SMTO_ABORTIFHUNG | SMTO_ERRORONEXIT,
                                         kSendTimeoutMs, &shellResult)) {
                    return false;
                }
                // Tray-only notifications leave out ShellExperienceHost and
                // StartMenuExperienceHost. Notify all top-level windows after
                // Explorer has applied the new edge/work area. WM_SETTINGCHANGE
                // is marshalled by Windows, including the TraySettings string.
                // Never broadcast the private 0x5CA message to unrelated classes.
                // A hung recipient must not undo a successful taskbar move.
                DWORD_PTR result{};
                SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0,
                                    reinterpret_cast<LPARAM>(L"TraySettings"),
                                    SMTO_ABORTIFHUNG | SMTO_ERRORONEXIT,
                                    kBroadcastTimeoutMs, &result);
                return true;
            }
            Sleep(25);
        }
        return false;
    }

private:
    bool ReadActualEdge(unsigned& edge) const {
        APPBARDATA data{};
        data.cbSize = sizeof(data);
        data.hWnd = tray_;
        if (!SHAppBarMessage(ABM_GETTASKBARPOS, &data) || data.uEdge > ABE_BOTTOM) {
            return false;
        }
        edge = data.uEdge;
        return true;
    }

    HKEY key_{};
    HWND tray_{};
};

}  // namespace

std::wstring DescribeError(Result result) {
    switch (result) {
        case Result::Success: return {};
        case Result::Unavailable:
            return L"任务栏切换不可用：需要已启用原生任务栏位置设置的 Windows 11。";
        case Result::NotHorizontal:
            return L"任务栏位于左侧或右侧，未修改位置（仅支持上下切换）。";
        case Result::WriteFailed:
            return L"任务栏切换失败：无法保存系统位置设置。";
        case Result::ApplyFailedRestored:
            return L"任务栏切换失败，已恢复原位置。";
        case Result::ApplyFailedRestoreFailed:
            return L"任务栏切换未完成，请在 Windows 任务栏设置中检查位置。";
        case Result::Superseded:
            return L"任务栏位置已被其他设置操作更改。";
    }
    return {};
}

bool ReadWindowsState(State& state) {
    WindowsBackend backend;
    return backend.ReadState(state);
}

Result ToggleWindows() {
    try {
        WindowsBackend backend;
        return Toggle(backend);
    } catch (...) {
        return Result::ApplyFailedRestoreFailed;
    }
}

}  // namespace taskbar
