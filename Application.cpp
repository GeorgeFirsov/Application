#include "framework.h"
#include "Application.h"
#include "Resource.h"
#include "ServiceControlClient.h"
#include "TrayManager.h"
#include "SingleInstance.h"

#include <string>

#define MAX_LOADSTRING 100

ATOM MyRegisterClass(HINSTANCE hInstance);
BOOL InitInstance(HINSTANCE hInstance, int nCmdShow, LPCWSTR lpCmdLine);
LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);

namespace
{
    constexpr UINT_PTR kStatePollingTimerId = 1;
    constexpr UINT kStatePollingIntervalMs = 5000;

    struct AppUiState
    {
        bool authenticated = false;
        bool hasLicense = false;
        bool blocked = true;
        std::wstring username;
        std::wstring expirationDate;
        std::wstring errorMessage;
    };

    struct AppControls
    {
        HWND statusText = nullptr;
        HWND userText = nullptr;
        HWND licenseText = nullptr;
        HWND antivirusStatusText = nullptr;
        HWND errorText = nullptr;
        HWND loginLabel = nullptr;
        HWND loginEdit = nullptr;
        HWND passwordLabel = nullptr;
        HWND passwordEdit = nullptr;
        HWND loginButton = nullptr;
        HWND logoutButton = nullptr;
        HWND activationLabel = nullptr;
        HWND activationEdit = nullptr;
        HWND activateButton = nullptr;
    };

    HINSTANCE g_instance = nullptr;
    WCHAR g_windowTitle[MAX_LOADSTRING] = {};
    WCHAR g_windowClass[MAX_LOADSTRING] = {};
    HWND g_mainWindow = nullptr;
    AppControls g_controls;
    AppUiState g_state;

    void SetControlText(HWND control, const std::wstring& text)
    {
        if (control != nullptr)
        {
            SetWindowTextW(control, text.c_str());
        }
    }

    void ShowControl(HWND control, bool visible)
    {
        if (control != nullptr)
        {
            ShowWindow(control, visible ? SW_SHOW : SW_HIDE);
        }
    }

    std::wstring ReadWindowText(HWND control)
    {
        if (control == nullptr)
        {
            return L"";
        }

        int length = GetWindowTextLengthW(control);
        if (length <= 0)
        {
            return L"";
        }

        std::wstring text(static_cast<size_t>(length) + 1, L'\0');
        GetWindowTextW(control, text.data(), length + 1);
        text.resize(static_cast<size_t>(length));
        return text;
    }

    void ClearEdit(HWND control)
    {
        if (control != nullptr)
        {
            SetWindowTextW(control, L"");
        }
    }

    std::wstring MapLoginStatusToMessage(DWORD statusCode)
    {
        switch (statusCode)
        {
        case ERROR_SUCCESS:
            return L"";
        case ERROR_LOGON_FAILURE:
            return L"Ошибка аутентификации. Проверьте логин и пароль.";
        case ERROR_INVALID_DATA:
            return L"Сервер вернул неожиданный ответ при входе.";
        case ERROR_INVALID_PARAMETER:
            return L"Не переданы обязательные данные для входа.";
        case ERROR_GEN_FAILURE:
            return L"Не удалось выполнить вход. Общая ошибка службы или сервера.";
        case 12002:
            return L"Не удалось выполнить вход: сервер не ответил вовремя.";
        case 12007:
            return L"Не удалось выполнить вход: не найден адрес сервера.";
        case 12029:
            return L"Не удалось выполнить вход: нет соединения с сервером.";
        case 12037:
            return L"Не удалось выполнить вход: ошибка SSL-сертификата.";
        case 12175:
            return L"Не удалось выполнить вход: ошибка TLS/SSL.";
        default:
            return L"Не удалось выполнить вход. Код ошибки: " + std::to_wstring(statusCode);
        }
    }

    std::wstring MapActivationStatusToMessage(DWORD statusCode)
    {
        switch (statusCode)
        {
        case ERROR_SUCCESS:
            return L"";
        case ERROR_NOT_FOUND:
            return L"Ошибка активации. Проверьте код активации.";
        case ERROR_ACCESS_DENIED:
            return L"Ошибка активации. Пользователь не аутентифицирован.";
        case ERROR_INVALID_PARAMETER:
            return L"Ошибка активации. Не переданы обязательные параметры.";
        case ERROR_INVALID_DATA:
            return L"Сервер вернул неожиданный ответ при активации.";
        case ERROR_GEN_FAILURE:
            return L"Не удалось выполнить активацию. Общая ошибка службы или сервера.";
        case 12002:
            return L"Не удалось выполнить активацию: сервер не ответил вовремя.";
        case 12007:
            return L"Не удалось выполнить активацию: не найден адрес сервера.";
        case 12029:
            return L"Не удалось выполнить активацию: нет соединения с сервером.";
        case 12037:
            return L"Не удалось выполнить активацию: ошибка SSL-сертификата.";
        case 12175:
            return L"Не удалось выполнить активацию: ошибка TLS/SSL.";
        default:
            return L"Не удалось выполнить активацию. Код ошибки: " + std::to_wstring(statusCode);
        }
    }

    void UpdateWindowControls()
    {
        const bool showAuth = !g_state.authenticated;
        const bool showActivation = g_state.authenticated && !g_state.hasLicense;
        const bool antivirusUnlocked = g_state.authenticated && g_state.hasLicense && !g_state.blocked;

        SetControlText(g_controls.statusText,
            showAuth
            ? L"Пользователь не аутентифицирован."
            : (g_state.hasLicense ? L"Пользователь аутентифицирован." : L"Пользователь аутентифицирован. Требуется лицензия."));

        SetControlText(g_controls.userText,
            g_state.authenticated ? (L"Логин: " + g_state.username) : L"Логин: —");

        SetControlText(g_controls.licenseText,
            g_state.hasLicense ? (L"Срок действия лицензии: " + g_state.expirationDate) : L"Лицензия отсутствует.");

        SetControlText(g_controls.antivirusStatusText,
            antivirusUnlocked ? L"Функциональность антивируса разблокирована." : L"Функциональность антивируса заблокирована.");

        SetControlText(g_controls.errorText, g_state.errorMessage);

        ShowControl(g_controls.loginLabel, showAuth);
        ShowControl(g_controls.loginEdit, showAuth);
        ShowControl(g_controls.passwordLabel, showAuth);
        ShowControl(g_controls.passwordEdit, showAuth);
        ShowControl(g_controls.loginButton, showAuth);

        ShowControl(g_controls.logoutButton, g_state.authenticated);

        ShowControl(g_controls.activationLabel, showActivation);
        ShowControl(g_controls.activationEdit, showActivation);
        ShowControl(g_controls.activateButton, showActivation);
    }

    void CreateControls(HWND hWnd)
    {
        g_controls.statusText = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE,
            20, 20, 640, 20, hWnd, reinterpret_cast<HMENU>(IDC_STATUS_TEXT), g_instance, nullptr);

        g_controls.userText = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE,
            20, 50, 640, 20, hWnd, reinterpret_cast<HMENU>(IDC_USER_TEXT), g_instance, nullptr);

        g_controls.licenseText = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE,
            20, 80, 640, 20, hWnd, reinterpret_cast<HMENU>(IDC_LICENSE_TEXT), g_instance, nullptr);

        g_controls.antivirusStatusText = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE,
            20, 110, 760, 20, hWnd, reinterpret_cast<HMENU>(IDC_ANTIVIRUS_STATUS), g_instance, nullptr);

        g_controls.errorText = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE,
            20, 140, 800, 60, hWnd, reinterpret_cast<HMENU>(IDC_ERROR_TEXT), g_instance, nullptr);

        g_controls.loginLabel = CreateWindowW(L"STATIC", L"Логин:", WS_CHILD | WS_VISIBLE,
            20, 220, 100, 20, hWnd, reinterpret_cast<HMENU>(IDC_LOGIN_LABEL), g_instance, nullptr);

        g_controls.loginEdit = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
            130, 216, 220, 24, hWnd, reinterpret_cast<HMENU>(IDC_LOGIN_EDIT), g_instance, nullptr);

        g_controls.passwordLabel = CreateWindowW(L"STATIC", L"Пароль:", WS_CHILD | WS_VISIBLE,
            20, 255, 100, 20, hWnd, reinterpret_cast<HMENU>(IDC_PASSWORD_LABEL), g_instance, nullptr);

        g_controls.passwordEdit = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL | ES_PASSWORD,
            130, 251, 220, 24, hWnd, reinterpret_cast<HMENU>(IDC_PASSWORD_EDIT), g_instance, nullptr);

        g_controls.loginButton = CreateWindowW(L"BUTTON", L"Войти", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            370, 232, 120, 32, hWnd, reinterpret_cast<HMENU>(IDC_LOGIN_BUTTON), g_instance, nullptr);

        g_controls.logoutButton = CreateWindowW(L"BUTTON", L"Выйти", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            510, 46, 120, 30, hWnd, reinterpret_cast<HMENU>(IDC_LOGOUT_BUTTON), g_instance, nullptr);

        g_controls.activationLabel = CreateWindowW(L"STATIC", L"Код активации:", WS_CHILD | WS_VISIBLE,
            20, 320, 120, 20, hWnd, reinterpret_cast<HMENU>(IDC_ACTIVATION_LABEL), g_instance, nullptr);

        g_controls.activationEdit = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
            150, 316, 260, 24, hWnd, reinterpret_cast<HMENU>(IDC_ACTIVATION_EDIT), g_instance, nullptr);

        g_controls.activateButton = CreateWindowW(L"BUTTON", L"Активировать", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            430, 312, 120, 32, hWnd, reinterpret_cast<HMENU>(IDC_ACTIVATE_BUTTON), g_instance, nullptr);

        UpdateWindowControls();
    }

    void RefreshStateFromService(bool setGenericErrorOnTransportFailure)
    {
        ServiceUserInfo userInfo;
        if (!GetCurrentUserInfo(userInfo))
        {
            g_state.authenticated = false;
            g_state.hasLicense = false;
            g_state.blocked = true;
            g_state.username.clear();
            g_state.expirationDate.clear();
            if (setGenericErrorOnTransportFailure)
            {
                g_state.errorMessage = L"Не удалось получить состояние службы.";
            }
            UpdateWindowControls();
            return;
        }

        if (userInfo.statusCode != ERROR_SUCCESS || !userInfo.authenticated)
        {
            g_state.authenticated = false;
            g_state.hasLicense = false;
            g_state.blocked = true;
            g_state.username.clear();
            g_state.expirationDate.clear();
            UpdateWindowControls();
            return;
        }

        g_state.authenticated = true;
        g_state.username = userInfo.username;

        ServiceLicenseInfo licenseInfo;
        if (!GetCurrentLicenseInfo(licenseInfo))
        {
            g_state.hasLicense = false;
            g_state.blocked = true;
            g_state.expirationDate.clear();
            if (setGenericErrorOnTransportFailure)
            {
                g_state.errorMessage = L"Не удалось получить статус лицензии.";
            }
            UpdateWindowControls();
            return;
        }

        if (licenseInfo.statusCode == ERROR_SUCCESS && licenseInfo.hasLicense)
        {
            g_state.hasLicense = true;
            g_state.blocked = licenseInfo.blocked;
            g_state.expirationDate = licenseInfo.expirationDate;
        }
        else if (licenseInfo.statusCode == ERROR_NOT_FOUND)
        {
            g_state.hasLicense = false;
            g_state.blocked = true;
            g_state.expirationDate.clear();
        }
        else if (licenseInfo.statusCode == ERROR_ACCESS_DENIED)
        {
            g_state.authenticated = false;
            g_state.hasLicense = false;
            g_state.blocked = true;
            g_state.username.clear();
            g_state.expirationDate.clear();
        }
        else
        {
            g_state.hasLicense = false;
            g_state.blocked = true;
            g_state.expirationDate.clear();
            if (setGenericErrorOnTransportFailure)
            {
                g_state.errorMessage = L"Не удалось обновить информацию о лицензии. Код ошибки: " + std::to_wstring(licenseInfo.statusCode);
            }
        }

        UpdateWindowControls();
    }

    void StopServiceAndCloseWindow(HWND hWnd)
    {
        if (!RequestServiceStop())
        {
            MessageBoxW(hWnd, L"Не удалось остановить Windows-службу через RPC.", L"Application", MB_OK | MB_ICONERROR);
            return;
        }

        DestroyWindow(hWnd);
    }

    void HandleLogin()
    {
        const std::wstring username = ReadWindowText(g_controls.loginEdit);
        const std::wstring password = ReadWindowText(g_controls.passwordEdit);

        DWORD statusCode = ERROR_GEN_FAILURE;
        std::wstring serverMessage;
        if (!RequestLogin(username, password, statusCode, serverMessage))
        {
            g_state.authenticated = false;
            g_state.hasLicense = false;
            g_state.blocked = true;
            g_state.username.clear();
            g_state.expirationDate.clear();
            g_state.errorMessage = L"Не удалось вызвать Windows-службу по RPC.";
            UpdateWindowControls();
            return;
        }

        if (statusCode != ERROR_SUCCESS)
        {
            g_state.authenticated = false;
            g_state.hasLicense = false;
            g_state.blocked = true;
            g_state.username.clear();
            g_state.expirationDate.clear();
            g_state.errorMessage = !serverMessage.empty() ? serverMessage : MapLoginStatusToMessage(statusCode);
            UpdateWindowControls();
            return;
        }

        g_state.errorMessage.clear();
        ClearEdit(g_controls.passwordEdit);
        RefreshStateFromService(true);
    }

    void HandleLogout()
    {
        DWORD statusCode = ERROR_GEN_FAILURE;
        if (!RequestLogout(statusCode) || statusCode != ERROR_SUCCESS)
        {
            g_state.errorMessage = L"Не удалось выполнить выход из учётной записи.";
            UpdateWindowControls();
            return;
        }

        g_state = {};
        g_state.blocked = true;
        ClearEdit(g_controls.passwordEdit);
        ClearEdit(g_controls.activationEdit);
        UpdateWindowControls();
    }

    void HandleActivation()
    {
        const std::wstring activationCode = ReadWindowText(g_controls.activationEdit);

        DWORD statusCode = ERROR_GEN_FAILURE;
        std::wstring serverMessage;
        if (!RequestProductActivation(activationCode, statusCode, serverMessage))
        {
            g_state.hasLicense = false;
            g_state.blocked = true;
            g_state.expirationDate.clear();
            g_state.errorMessage = L"Не удалось вызвать Windows-службу по RPC.";
            UpdateWindowControls();
            return;
        }

        if (statusCode != ERROR_SUCCESS)
        {
            g_state.hasLicense = false;
            g_state.blocked = true;
            g_state.expirationDate.clear();
            g_state.errorMessage = !serverMessage.empty() ? serverMessage : MapActivationStatusToMessage(statusCode);
            UpdateWindowControls();
            return;
        }

        g_state.errorMessage.clear();
        RefreshStateFromService(true);
    }
}

ATOM MyRegisterClass(HINSTANCE hInstance)
{
    WNDCLASSEXW windowClass = {};
    windowClass.cbSize = sizeof(WNDCLASSEXW);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = WndProc;
    windowClass.hInstance = hInstance;
    windowClass.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    windowClass.lpszMenuName = MAKEINTRESOURCEW(IDC_APPLICATION);
    windowClass.lpszClassName = g_windowClass;
    windowClass.hIconSm = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON_SMALL));
    return RegisterClassExW(&windowClass);
}

BOOL InitInstance(HINSTANCE hInstance, int nCmdShow, LPCWSTR lpCmdLine)
{
    g_instance = hInstance;

    g_mainWindow = CreateWindowW(
        g_windowClass,
        g_windowTitle,
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        0,
        900,
        500,
        nullptr,
        nullptr,
        hInstance,
        nullptr);

    if (g_mainWindow == nullptr)
    {
        return FALSE;
    }

    CreateControls(g_mainWindow);
    AddTrayIcon(g_mainWindow);
    SetTimer(g_mainWindow, kStatePollingTimerId, kStatePollingIntervalMs, nullptr);
    RefreshStateFromService(true);

    if (!ShouldStartHidden(lpCmdLine))
    {
        ShowWindow(g_mainWindow, nCmdShow);
        UpdateWindow(g_mainWindow);
    }

    return TRUE;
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

    LoadStringW(hInstance, IDS_APP_TITLE, g_windowTitle, MAX_LOADSTRING);
    LoadStringW(hInstance, IDC_APPLICATION, g_windowClass, MAX_LOADSTRING);

    MyRegisterClass(hInstance);

    if (!InitInstance(hInstance, nCmdShow, lpCmdLine))
    {
        CloseApplicationMutex();
        return 0;
    }

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0))
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    return static_cast<int>(message.wParam);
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
        const int controlId = LOWORD(wParam);

        if (controlId == IDM_EXIT || IDM_TRAY_EXIT == controlId)
        {
            StopServiceAndCloseWindow(hWnd);
            return 0;
        }

        if (controlId == IDM_TRAY_OPEN)
        {
            ShowMainWindowFromTray(hWnd);
            return 0;
        }

        if (controlId == IDC_LOGIN_BUTTON)
        {
            HandleLogin();
            return 0;
        }

        if (controlId == IDC_LOGOUT_BUTTON)
        {
            HandleLogout();
            return 0;
        }

        if (controlId == IDC_ACTIVATE_BUTTON)
        {
            HandleActivation();
            return 0;
        }

        return DefWindowProcW(hWnd, message, wParam, lParam);
    }

    case WM_TIMER:
        if (wParam == kStatePollingTimerId)
        {
            RefreshStateFromService(false);
            return 0;
        }
        break;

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
        PAINTSTRUCT paintStruct;
        HDC deviceContext = BeginPaint(hWnd, &paintStruct);
        UNREFERENCED_PARAMETER(deviceContext);
        EndPaint(hWnd, &paintStruct);
        return 0;
    }

    case WM_DESTROY:
        KillTimer(hWnd, kStatePollingTimerId);
        RemoveTrayIcon(hWnd);
        CloseApplicationMutex();
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hWnd, message, wParam, lParam);
}