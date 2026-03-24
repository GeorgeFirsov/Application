#include "framework.h"
#include "Application.h"
#include "TrayManager.h"
#include "SingleInstance.h"

#define MAX_LOADSTRING 100

HINSTANCE hInst;
WCHAR szTitle[MAX_LOADSTRING];
WCHAR szWindowClass[MAX_LOADSTRING];
HWND g_mainWindow = nullptr;

ATOM MyRegisterClass(HINSTANCE hInstance);
BOOL InitInstance(HINSTANCE hInstance, int nCmdShow, LPWSTR lpCmdLine);
LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);

int APIENTRY wWinMain(
    _In_ HINSTANCE hInstance,
    _In_opt_ HINSTANCE hPrevInstance,
    _In_ LPWSTR lpCmdLine,
    _In_ int nCmdShow)
{
    UNREFERENCED_PARAMETER(hPrevInstance);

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

    return (int)msg.wParam;
}

ATOM MyRegisterClass(HINSTANCE hInstance)
{
    WNDCLASSEXW wcex;

    wcex.cbSize = sizeof(WNDCLASSEXW);
    wcex.style = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc = WndProc;
    wcex.cbClsExtra = 0;
    wcex.cbWndExtra = 0;
    wcex.hInstance = hInstance;
    wcex.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APPLICATION));
    wcex.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wcex.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wcex.lpszMenuName = MAKEINTRESOURCEW(IDC_APPLICATION);
    wcex.lpszClassName = szWindowClass;
    wcex.hIconSm = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_SMALL));

    return RegisterClassExW(&wcex);
}

BOOL InitInstance(HINSTANCE hInstance, int nCmdShow, LPWSTR lpCmdLine)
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

    if (!StartWithHiddenWindow(lpCmdLine))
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
        int wmId = LOWORD(wParam);

        if (wmId == IDM_EXIT)
        {
            DestroyWindow(hWnd);
            return 0;
        }

        if (wmId == IDM_TRAY_OPEN)
        {
            ShowMainWindowFromTray(hWnd);
            return 0;
        }

        if (wmId == IDM_TRAY_EXIT)
        {
            DestroyWindow(hWnd);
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
