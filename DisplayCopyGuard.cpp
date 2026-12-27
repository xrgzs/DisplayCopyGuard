// DisplayCopyGuard.cpp : 定义应用程序的入口点。
//

#include "framework.h"
#include "DisplayCopyGuard.h"
#include "DisplayConfig.h"
#include "Settings.h"

#include <commctrl.h>
#include <shellapi.h>
#include <dbt.h>
#include <cstdio>
#include <cwchar>
#include <string>

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "comctl32.lib")

// 启用 Common Controls v6，让系统控件使用现代视觉样式。
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' " \
						"version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

#define MAX_LOADSTRING 100

namespace
{
const wchar_t* const kWindowClass = L"DisplayCopyGuardMainWindow";
const wchar_t* const kMutexName = L"Local\\DisplayCopyGuard.SingleInstance";

constexpr UINT WM_TRAYICON = WM_APP + 1;
constexpr UINT WM_SHOWCONFIG = WM_APP + 2;
constexpr UINT_PTR TIMER_ENFORCE = 1;
constexpr UINT_PTR TIMER_DEBOUNCE = 2;
constexpr UINT TRAY_ICON_ID = 1;
constexpr UINT DEBOUNCE_MS = 1500;

struct ConfigContext
{
    AppSettings settings;
};

HINSTANCE g_hInst = nullptr;
HWND g_hWnd = nullptr;
HWND g_dialogWnd = nullptr;
HICON g_iconSmall = nullptr;
HICON g_iconLarge = nullptr;
UINT g_taskbarCreatedMessage = 0;
bool g_trayAdded = false;
bool g_lastEnforceFailed = false;
AppSettings g_settings;

DisplayTarget CurrentTarget()
{
    return DisplayTarget{g_settings.width, g_settings.height, g_settings.refreshHz};
}
}

// 全局变量:
WCHAR szTitle[MAX_LOADSTRING];                  // 标题栏文本

// 此代码模块中包含的函数的前向声明:
ATOM                MyRegisterClass(HINSTANCE hInstance);
BOOL                InitInstance(HINSTANCE, int);
LRESULT CALLBACK    WndProc(HWND, UINT, WPARAM, LPARAM);
INT_PTR CALLBACK    About(HWND, UINT, WPARAM, LPARAM);
INT_PTR CALLBACK    ConfigDlgProc(HWND, UINT, WPARAM, LPARAM);

void AddTrayIcon();
void RemoveTrayIcon();
void UpdateTrayTip();
void ShowTrayMenu();
void ShowConfigDialog();
void EnforceNow();
void ResetEnforceTimer();
void CommitSettings(const AppSettings& settings);
void NotifyBalloon(const wchar_t* title, const wchar_t* text);
void CenterDialog(HWND hDlg);
void UpdateStatusText(HWND hDlg);
bool ReadDialogValues(HWND hDlg, AppSettings& settings);

int APIENTRY wWinMain(_In_ HINSTANCE hInstance,
                     _In_opt_ HINSTANCE hPrevInstance,
                     _In_ LPWSTR    lpCmdLine,
                     _In_ int       nCmdShow)
{
    UNREFERENCED_PARAMETER(hPrevInstance);
    UNREFERENCED_PARAMETER(nCmdShow);

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    INITCOMMONCONTROLSEX commonControls{sizeof(commonControls), ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES};
    InitCommonControlsEx(&commonControls);

    // 单实例：重复启动时把已有实例的设置窗口叫到前台。
    HANDLE mutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (mutex != nullptr && GetLastError() == ERROR_ALREADY_EXISTS)
    {
        if (HWND existing = FindWindowW(kWindowClass, nullptr))
        {
            PostMessageW(existing, WM_SHOWCONFIG, 0, 0);
        }
        CloseHandle(mutex);
        return 0;
    }

    g_hInst = hInstance;
    g_settings = LoadSettings();

    // 首次运行时把默认配置写入注册表，便于用户直接查看和修改。
    if (!SettingsKeyExists())
    {
        SaveSettings(g_settings);
    }

    g_iconLarge = static_cast<HICON>(LoadImageW(hInstance, MAKEINTRESOURCEW(IDI_DISPLAYCOPYGUARD), IMAGE_ICON,
                                                GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON),
                                                LR_DEFAULTCOLOR));
    g_iconSmall = static_cast<HICON>(LoadImageW(hInstance, MAKEINTRESOURCEW(IDI_DISPLAYCOPYGUARD), IMAGE_ICON,
                                                GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                                LR_DEFAULTCOLOR));

    // 初始化全局字符串
    LoadStringW(hInstance, IDS_APP_TITLE, szTitle, MAX_LOADSTRING);
    MyRegisterClass(hInstance);

    // 执行应用程序初始化:
    if (!InitInstance (hInstance, nCmdShow))
    {
        if (mutex != nullptr) CloseHandle(mutex);
        return FALSE;
    }

    // 开机自启动（--tray）时保持静默；手动启动时直接打开设置窗口。
    const bool silentStart = lpCmdLine != nullptr && wcsstr(lpCmdLine, L"--tray") != nullptr;
    if (!silentStart)
    {
        PostMessageW(g_hWnd, WM_SHOWCONFIG, 0, 0);
    }

    MSG msg;

    // 主消息循环:
    while (GetMessage(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    if (mutex != nullptr) CloseHandle(mutex);
    return static_cast<int>(msg.wParam);
}



//
//  函数: MyRegisterClass()
//
//  目标: 注册窗口类。
//
ATOM MyRegisterClass(HINSTANCE hInstance)
{
    WNDCLASSEXW wcex{};

    wcex.cbSize = sizeof(WNDCLASSEX);

    wcex.style          = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc    = WndProc;
    wcex.cbClsExtra     = 0;
    wcex.cbWndExtra     = 0;
    wcex.hInstance      = hInstance;
    wcex.hIcon          = g_iconLarge;
    wcex.hCursor        = LoadCursor(nullptr, IDC_ARROW);
    wcex.hbrBackground  = (HBRUSH)(COLOR_WINDOW+1);
    wcex.lpszMenuName   = nullptr;
    wcex.lpszClassName  = kWindowClass;
    wcex.hIconSm        = g_iconSmall;

    return RegisterClassExW(&wcex);
}

//
//   函数: InitInstance(HINSTANCE, int)
//
//   目标: 创建隐藏的消息窗口、托盘图标并启动守护
//
BOOL InitInstance(HINSTANCE hInstance, int nCmdShow)
{
   UNREFERENCED_PARAMETER(nCmdShow);

   g_hInst = hInstance;

   // 隐藏的顶层窗口：接收托盘消息、显示变更广播和定时器。
   g_hWnd = CreateWindowExW(WS_EX_TOOLWINDOW, kWindowClass, szTitle, WS_POPUP,
                            0, 0, 0, 0, nullptr, nullptr, hInstance, nullptr);

   if (!g_hWnd)
   {
      return FALSE;
   }

   g_taskbarCreatedMessage = RegisterWindowMessageW(L"TaskbarCreated");

   // 首次运行或程序路径变化时，确保开机自启动项指向当前可执行文件。
   if (g_settings.autoStart)
   {
      SetAutoStart(true);
   }

   AddTrayIcon();
   ResetEnforceTimer();
   EnforceNow();

   return TRUE;
}

//
//  函数: WndProc(HWND, UINT, WPARAM, LPARAM)
//
//  目标: 处理主窗口的消息。
//
//  WM_COMMAND  - 处理应用程序菜单
//  WM_PAINT    - 绘制主窗口
//  WM_DESTROY  - 发送退出消息并返回
//
//
LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (g_taskbarCreatedMessage != 0 && message == g_taskbarCreatedMessage)
    {
        // 资源管理器重启后需要重新添加托盘图标。
        g_trayAdded = false;
        AddTrayIcon();
        return 0;
    }

    switch (message)
    {
    case WM_TRAYICON:
        switch (LOWORD(lParam))
        {
        case WM_LBUTTONUP:
        case WM_LBUTTONDBLCLK:
            ShowConfigDialog();
            break;
        case WM_RBUTTONUP:
        case WM_CONTEXTMENU:
            ShowTrayMenu();
            break;
        default:
            break;
        }
        break;

    case WM_SHOWCONFIG:
        ShowConfigDialog();
        break;

    case WM_TIMER:
        if (wParam == TIMER_ENFORCE)
        {
            EnforceNow();
        }
        else if (wParam == TIMER_DEBOUNCE)
        {
            KillTimer(hWnd, TIMER_DEBOUNCE);
            EnforceNow();
        }
        break;

    case WM_DISPLAYCHANGE:
        // 分辨率/拓扑变化后稍等片刻再统一处理，避免驱动尚未就绪。
        SetTimer(hWnd, TIMER_DEBOUNCE, DEBOUNCE_MS, nullptr);
        break;

    case WM_DEVICECHANGE:
        if (wParam == DBT_DEVNODES_CHANGED)
        {
            SetTimer(hWnd, TIMER_DEBOUNCE, DEBOUNCE_MS, nullptr);
        }
        break;

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDM_TRAY_CONFIG:
            ShowConfigDialog();
            break;
        case IDM_TRAY_APPLY:
        {
            DisplayStatus status;
            EnsureCloneMode(CurrentTarget(), &status);
            UpdateTrayTip();
            g_lastEnforceFailed = !status.matchesTarget;
            break;
        }
        case IDM_TRAY_GUARD:
            g_settings.guardEnabled = !g_settings.guardEnabled;
            SaveSettings(g_settings);
            ResetEnforceTimer();
            if (g_settings.guardEnabled)
            {
                EnforceNow();
            }
            break;
        case IDM_TRAY_AUTOSTART:
            g_settings.autoStart = !g_settings.autoStart;
            SaveSettings(g_settings);
            SetAutoStart(g_settings.autoStart);
            break;
        case IDM_ABOUT:
            DialogBoxW(g_hInst, MAKEINTRESOURCEW(IDD_ABOUTBOX), hWnd, About);
            break;
        case IDM_TRAY_EXIT:
        case IDM_EXIT:
            DestroyWindow(hWnd);
            break;
        default:
            break;
        }
        break;

    case WM_ENDSESSION:
        if (wParam != 0)
        {
            RemoveTrayIcon();
        }
        break;

    case WM_DESTROY:
        KillTimer(hWnd, TIMER_ENFORCE);
        KillTimer(hWnd, TIMER_DEBOUNCE);
        RemoveTrayIcon();
        PostQuitMessage(0);
        break;

    default:
        return DefWindowProc(hWnd, message, wParam, lParam);
    }
    return 0;
}

// “关于”框的消息处理程序。
INT_PTR CALLBACK About(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
{
    UNREFERENCED_PARAMETER(lParam);
    switch (message)
    {
    case WM_INITDIALOG:
        return (INT_PTR)TRUE;

    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)
        {
            EndDialog(hDlg, LOWORD(wParam));
            return (INT_PTR)TRUE;
        }
        break;
    }
    return (INT_PTR)FALSE;
}

// ---------------------------------------------------------------------------
// 托盘图标
// ---------------------------------------------------------------------------

void AddTrayIcon()
{
    if (g_trayAdded || g_hWnd == nullptr)
    {
        return;
    }

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_hWnd;
    nid.uID = TRAY_ICON_ID;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.hIcon = g_iconSmall != nullptr ? g_iconSmall : LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(nid.szTip, L"DisplayCopyGuard");

    if (Shell_NotifyIconW(NIM_ADD, &nid))
    {
        g_trayAdded = true;
        UpdateTrayTip();
    }
}

void RemoveTrayIcon()
{
    if (!g_trayAdded)
    {
        return;
    }

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_hWnd;
    nid.uID = TRAY_ICON_ID;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    g_trayAdded = false;
}

void UpdateTrayTip()
{
    if (!g_trayAdded)
    {
        return;
    }

    const DisplayStatus status = QueryDisplayStatus();
    const wchar_t* mode = status.activeDisplayCount <= 1 ? L"单屏" : (status.isClone ? L"复制" : L"扩展");

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_hWnd;
    nid.uID = TRAY_ICON_ID;
    nid.uFlags = NIF_TIP;
    swprintf_s(nid.szTip, L"DisplayCopyGuard - %s %dx%d@%dHz", mode, status.width, status.height,
               status.refreshHz);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void NotifyBalloon(const wchar_t* title, const wchar_t* text)
{
    if (!g_trayAdded)
    {
        return;
    }

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_hWnd;
    nid.uID = TRAY_ICON_ID;
    nid.uFlags = NIF_INFO;
    nid.dwInfoFlags = NIIF_INFO;
    wcscpy_s(nid.szInfoTitle, title);
    wcscpy_s(nid.szInfo, text);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void ShowTrayMenu()
{
    HMENU menu = LoadMenuW(g_hInst, MAKEINTRESOURCEW(IDR_TRAYMENU));
    if (menu == nullptr)
    {
        return;
    }

    HMENU popup = GetSubMenu(menu, 0);
    if (popup != nullptr)
    {
        CheckMenuItem(popup, IDM_TRAY_GUARD,
                      MF_BYCOMMAND | (g_settings.guardEnabled ? MF_CHECKED : MF_UNCHECKED));
        CheckMenuItem(popup, IDM_TRAY_AUTOSTART,
                      MF_BYCOMMAND | (g_settings.autoStart ? MF_CHECKED : MF_UNCHECKED));

        POINT pt{};
        GetCursorPos(&pt);
        SetForegroundWindow(g_hWnd);
        TrackPopupMenu(popup, TPM_RIGHTBUTTON | TPM_LEFTALIGN | TPM_BOTTOMALIGN, pt.x, pt.y, 0, g_hWnd,
                       nullptr);
        PostMessageW(g_hWnd, WM_NULL, 0, 0);
    }

    DestroyMenu(menu);
}

// ---------------------------------------------------------------------------
// 守护逻辑
// ---------------------------------------------------------------------------

void EnforceNow()
{
    if (!g_settings.guardEnabled)
    {
        return;
    }

    DisplayStatus status;
    const bool ok = EnsureCloneMode(CurrentTarget(), &status);
    UpdateTrayTip();

    if (!ok && !g_lastEnforceFailed)
    {
        NotifyBalloon(L"DisplayCopyGuard", L"未能切换到目标显示模式，请检查显示器是否支持该分辨率。");
    }
    g_lastEnforceFailed = !ok;
}

void ResetEnforceTimer()
{
    if (g_hWnd == nullptr)
    {
        return;
    }

    KillTimer(g_hWnd, TIMER_ENFORCE);
    if (g_settings.guardEnabled)
    {
        SetTimer(g_hWnd, TIMER_ENFORCE, static_cast<UINT>(g_settings.enforceIntervalSec) * 1000u, nullptr);
    }
}

void CommitSettings(const AppSettings& settings)
{
    g_settings = settings;
    SaveSettings(g_settings);
    SetAutoStart(g_settings.autoStart);
    ResetEnforceTimer();

    if (g_settings.guardEnabled)
    {
        EnforceNow();
    }
    else
    {
        UpdateTrayTip();
    }
}

// ---------------------------------------------------------------------------
// 设置窗口
// ---------------------------------------------------------------------------

void CenterDialog(HWND hDlg)
{
    RECT rc{};
    if (!GetWindowRect(hDlg, &rc))
    {
        return;
    }

    const int width = rc.right - rc.left;
    const int height = rc.bottom - rc.top;
    const int x = (GetSystemMetrics(SM_CXSCREEN) - width) / 2;
    const int y = (GetSystemMetrics(SM_CYSCREEN) - height) / 2;
    SetWindowPos(hDlg, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

bool ReadDialogValues(HWND hDlg, AppSettings& settings)
{
    BOOL ok = FALSE;

    const UINT width = GetDlgItemInt(hDlg, IDC_EDIT_WIDTH, &ok, FALSE);
    if (!ok || width < 640 || width > 16384)
    {
        return false;
    }

    const UINT height = GetDlgItemInt(hDlg, IDC_EDIT_HEIGHT, &ok, FALSE);
    if (!ok || height < 480 || height > 16384)
    {
        return false;
    }

    const UINT hz = GetDlgItemInt(hDlg, IDC_EDIT_HZ, &ok, FALSE);
    if (!ok || hz > 500)
    {
        return false;
    }

    const UINT interval = GetDlgItemInt(hDlg, IDC_EDIT_INTERVAL, &ok, FALSE);
    if (!ok || interval < 1 || interval > 3600)
    {
        return false;
    }

    settings.width = static_cast<int>(width);
    settings.height = static_cast<int>(height);
    settings.refreshHz = static_cast<int>(hz);
    settings.enforceIntervalSec = static_cast<int>(interval);
    settings.guardEnabled = IsDlgButtonChecked(hDlg, IDC_CHECK_GUARD) == BST_CHECKED;
    settings.autoStart = IsDlgButtonChecked(hDlg, IDC_CHECK_AUTOSTART) == BST_CHECKED;
    return true;
}

void UpdateStatusText(HWND hDlg)
{
    AppSettings preview = g_settings;
    ReadDialogValues(hDlg, preview);

    const DisplayTarget target{preview.width, preview.height, preview.refreshHz};
    const DisplayStatus status = QueryDisplayStatus();
    const std::wstring text = DescribeDisplayStatus(status, target);
    SetDlgItemTextW(hDlg, IDC_STATIC_STATUS, text.c_str());
}

void ShowConfigDialog()
{
    if (g_dialogWnd != nullptr)
    {
        SetForegroundWindow(g_dialogWnd);
        return;
    }

    ConfigContext ctx;
    ctx.settings = g_settings;

    const INT_PTR result = DialogBoxParamW(g_hInst, MAKEINTRESOURCEW(IDD_CONFIG), g_hWnd, ConfigDlgProc,
                                           reinterpret_cast<LPARAM>(&ctx));
    g_dialogWnd = nullptr;

    if (result == IDOK)
    {
        CommitSettings(ctx.settings);
    }
}

INT_PTR CALLBACK ConfigDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
{
    auto* ctx = reinterpret_cast<ConfigContext*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));

    switch (message)
    {
    case WM_INITDIALOG:
    {
        ctx = reinterpret_cast<ConfigContext*>(lParam);
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(ctx));
        g_dialogWnd = hDlg;

        SetDlgItemInt(hDlg, IDC_EDIT_WIDTH, static_cast<UINT>(ctx->settings.width), FALSE);
        SetDlgItemInt(hDlg, IDC_EDIT_HEIGHT, static_cast<UINT>(ctx->settings.height), FALSE);
        SetDlgItemInt(hDlg, IDC_EDIT_HZ, static_cast<UINT>(ctx->settings.refreshHz), FALSE);
        SetDlgItemInt(hDlg, IDC_EDIT_INTERVAL, static_cast<UINT>(ctx->settings.enforceIntervalSec), FALSE);
        CheckDlgButton(hDlg, IDC_CHECK_GUARD, ctx->settings.guardEnabled ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(hDlg, IDC_CHECK_AUTOSTART, ctx->settings.autoStart ? BST_CHECKED : BST_UNCHECKED);

        CenterDialog(hDlg);
        UpdateStatusText(hDlg);
        return (INT_PTR)TRUE;
    }

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDOK:
            if (ctx == nullptr || !ReadDialogValues(hDlg, ctx->settings))
            {
                MessageBoxW(hDlg,
                            L"请输入有效的数值：\n宽度 640-16384，高度 480-16384，刷新率 0-500，间隔 1-3600。",
                            L"DisplayCopyGuard", MB_ICONWARNING | MB_OK);
                return (INT_PTR)TRUE;
            }
            EndDialog(hDlg, IDOK);
            return (INT_PTR)TRUE;

        case IDCANCEL:
            EndDialog(hDlg, IDCANCEL);
            return (INT_PTR)TRUE;

        case IDC_BTN_APPLY:
            if (ctx == nullptr || !ReadDialogValues(hDlg, ctx->settings))
            {
                MessageBoxW(hDlg,
                            L"请输入有效的数值：\n宽度 640-16384，高度 480-16384，刷新率 0-500，间隔 1-3600。",
                            L"DisplayCopyGuard", MB_ICONWARNING | MB_OK);
                return (INT_PTR)TRUE;
            }
            CommitSettings(ctx->settings);
            UpdateStatusText(hDlg);
            return (INT_PTR)TRUE;

        default:
            break;
        }
        break;

    case WM_CLOSE:
        EndDialog(hDlg, IDCANCEL);
        return (INT_PTR)TRUE;

    default:
        break;
    }

    return (INT_PTR)FALSE;
}
