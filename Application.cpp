#include "framework.h"
#include "Application.h"
#include "ServiceControlClient.h"
#include "TrayManager.h"
#include "SingleInstance.h"

#define MAX_LOADSTRING 100

HINSTANCE hInst;
WCHAR szTitle[MAX_LOADSTRING];
WCHAR szWindowClass[MAX_LOADSTRING];
HWND g_mainWindow = nullptr;

ATOM MyRegisterClass(HINSTANCE hInstance);
BOOL InitInstance(HINSTANCE hInstance, int nCmdShow, LPCWSTR lpCmdLine);
LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);

namespace
{
    void StopServiceAndCloseWindow(HWND hWnd)
    {
        if (!RequestServiceStop())
        {
            MessageBoxW(hWnd, L"Не удалось остановить Windows-службу через RPC.", L"Application", MB_OK | MB_ICONERROR);
            return;
        }

        DestroyWindow(hWnd);
    }
}

int APIENTRY wWinMain(
    _In_ HINSTANCE hInstance,
    _In_opt_ HINSTANCE hPrevInstance,
    _In_ LPWSTR lpCmdLine,
    _In_ int nCmdShow)
{
    UNREFERENCED_PARAMETER(hPrevInstance);

    SaveApplicationPathForService();

    if (!IsStartedByService(kServiceName))
    {
        if (!EnsureServiceRunningAndWait(kServiceName, 30000))
        {
            MessageBoxW(nullptr, L"Не удалось запустить Windows-службу или дождаться состояния Running.", L"Application", MB_OK | MB_ICONERROR);
        }

        return 0;
    }

    if (!CreateApplicationMutex())
    {
        return 0;
    }

    LoadStringW(hInstance, IDS_APP_TITLE, szTitle, MAX_LOADSTRING);
    LoadStringW(hInstance, IDC_APPLICATION, szWindowClass, MAX_LOADSTRING);

    MyRegisterClass(hInstance);

    if (!InitInstance(hInstance, nCmdShow, lpCmdLine))
    {
        CloseApplicationMutex();
        return 0;
    }

    MSG msg;

    while (GetMessageW(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return static_cast<int>(msg.wParam);
}

ATOM MyRegisterClass(HINSTANCE hInstance)
{
    WNDCLASSEXW wcex = {};

    wcex.cbSize = sizeof(WNDCLASSEXW);
    wcex.style = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc = WndProc;
    wcex.hInstance = hInstance;
    wcex.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
    wcex.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wcex.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wcex.lpszMenuName = MAKEINTRESOURCEW(IDC_APPLICATION);
    wcex.lpszClassName = szWindowClass;
    wcex.hIconSm = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON_SMALL));

    return RegisterClassExW(&wcex);
}

BOOL InitInstance(HINSTANCE hInstance, int nCmdShow, LPCWSTR lpCmdLine)
{
    hInst = hInstance;

    g_mainWindow = CreateWindowW(
        szWindowClass,
        szTitle,
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        0,
        700,
        500,
        nullptr,
        nullptr,
        hInstance,
        nullptr);

    if (g_mainWindow == nullptr)
    {
        return FALSE;
    }

    AddTrayIcon(g_mainWindow);

    if (!ShouldStartHidden(lpCmdLine))
    {
        ShowWindow(g_mainWindow, nCmdShow);
        UpdateWindow(g_mainWindow);
    }

    return TRUE;
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == GetTaskbarCreatedMessage())
    {
        AddTrayIcon(hWnd);
        return 0;
    }

    switch (message)
    {
    case WM_COMMAND:
    {
        const int wmId = LOWORD(wParam);

        if (wmId == IDM_EXIT || wmId == IDM_TRAY_EXIT)
        {
            StopServiceAndCloseWindow(hWnd);
            return 0;
        }

        if (wmId == IDM_TRAY_OPEN)
        {
            ShowMainWindowFromTray(hWnd);
            return 0;
        }

        return DefWindowProcW(hWnd, message, wParam, lParam);
    }

    case WM_CLOSE:
        HideMainWindowToTray(hWnd);
        return 0;

    case WM_TRAYICON:
        if (lParam == WM_LBUTTONUP)
        {
            ShowMainWindowFromTray(hWnd);
            return 0;
        }

        if (lParam == WM_RBUTTONUP)
        {
            ShowTrayMenu(hWnd);
            return 0;
        }
        break;

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        UNREFERENCED_PARAMETER(hdc);
        EndPaint(hWnd, &ps);
        return 0;
    }

    case WM_DESTROY:
        RemoveTrayIcon(hWnd);
        CloseApplicationMutex();
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hWnd, message, wParam, lParam);
}
