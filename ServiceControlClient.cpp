#include "framework.h"
#include "ServiceControlClient.h"
#include "ServiceControlRpc_h.h"

#include <TlHelp32.h>
#include <fstream>
#include <string>
#include <vector>

#pragma comment(lib, "Advapi32.lib")
#pragma comment(lib, "Rpcrt4.lib")

void* __RPC_USER MIDL_user_allocate(size_t size)
{
    return malloc(size);
}

void __RPC_USER MIDL_user_free(void* pointer)
{
    free(pointer);
}

extern "C"
{
    long RpcGetCurrentUser(handle_t bindingHandle, long* isAuthenticated, long userNameBufferLength, wchar_t* userNameBuffer);
    long RpcLogin(handle_t bindingHandle, wchar_t* username, wchar_t* password, long errorMessageBufferLength, wchar_t* errorMessageBuffer);
    long RpcLogout(handle_t bindingHandle);
    long RpcGetLicenseInfo(handle_t bindingHandle, long* hasLicense, long* isBlocked, long expirationDateBufferLength, wchar_t* expirationDateBuffer);
    long RpcActivateProduct(handle_t bindingHandle, wchar_t* activationCode, long errorMessageBufferLength, wchar_t* errorMessageBuffer);
    void RpcStopService(handle_t bindingHandle);
}

namespace
{
    bool QueryServiceStatusProcess(SC_HANDLE serviceHandle, SERVICE_STATUS_PROCESS& status)
    {
        DWORD bytesNeeded = 0;
        ZeroMemory(&status, sizeof(status));

        return QueryServiceStatusEx(
            serviceHandle,
            SC_STATUS_PROCESS_INFO,
            reinterpret_cast<LPBYTE>(&status),
            sizeof(status),
            &bytesNeeded) != FALSE;
    }

    bool WaitForRunningState(SC_HANDLE serviceHandle, DWORD timeoutMs)
    {
        const DWORD startTick = GetTickCount();

        while (true)
        {
            SERVICE_STATUS_PROCESS status = {};
            if (!QueryServiceStatusProcess(serviceHandle, status))
            {
                return false;
            }

            if (status.dwCurrentState == SERVICE_RUNNING)
            {
                return true;
            }

            if (status.dwCurrentState == SERVICE_STOPPED)
            {
                return false;
            }

            if (GetTickCount() - startTick > timeoutMs)
            {
                return false;
            }

            Sleep(500);
        }
    }

    DWORD QueryServiceProcessId(const wchar_t* serviceName)
    {
        SC_HANDLE scmHandle = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
        if (scmHandle == nullptr)
        {
            return 0;
        }

        SC_HANDLE serviceHandle = OpenServiceW(scmHandle, serviceName, SERVICE_QUERY_STATUS);
        if (serviceHandle == nullptr)
        {
            CloseServiceHandle(scmHandle);
            return 0;
        }

        SERVICE_STATUS_PROCESS status = {};
        const bool success = QueryServiceStatusProcess(serviceHandle, status);

        CloseServiceHandle(serviceHandle);
        CloseServiceHandle(scmHandle);

        if (!success)
        {
            return 0;
        }

        return status.dwProcessId;
    }

    DWORD GetParentProcessId()
    {
        const DWORD currentProcessId = GetCurrentProcessId();
        HANDLE snapshotHandle = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snapshotHandle == INVALID_HANDLE_VALUE)
        {
            return 0;
        }

        PROCESSENTRY32W entry = {};
        entry.dwSize = sizeof(entry);

        DWORD parentProcessId = 0;

        if (Process32FirstW(snapshotHandle, &entry))
        {
            do
            {
                if (entry.th32ProcessID == currentProcessId)
                {
                    parentProcessId = entry.th32ParentProcessID;
                    break;
                }
            } while (Process32NextW(snapshotHandle, &entry));
        }

        CloseHandle(snapshotHandle);
        return parentProcessId;
    }

    std::wstring ExpandPath(const wchar_t* value)
    {
        DWORD required = ExpandEnvironmentStringsW(value, nullptr, 0);
        if (required == 0)
        {
            return L"";
        }

        std::wstring expanded(required, L'\0');
        ExpandEnvironmentStringsW(value, expanded.data(), required);

        while (!expanded.empty() && expanded.back() == L'\0')
        {
            expanded.pop_back();
        }

        return expanded;
    }

    bool CreateServiceBinding(RPC_BINDING_HANDLE& bindingHandle)
    {
        RPC_WSTR stringBinding = nullptr;
        bindingHandle = nullptr;

        RPC_STATUS status = RpcStringBindingComposeW(
            nullptr,
            reinterpret_cast<RPC_WSTR>(const_cast<wchar_t*>(kRpcProtocolSequence)),
            nullptr,
            reinterpret_cast<RPC_WSTR>(const_cast<wchar_t*>(kRpcEndpoint)),
            nullptr,
            &stringBinding);

        if (status != RPC_S_OK)
        {
            return false;
        }

        status = RpcBindingFromStringBindingW(stringBinding, &bindingHandle);
        RpcStringFreeW(&stringBinding);

        return status == RPC_S_OK;
    }

    std::vector<wchar_t> MakeMutableStringBuffer(const std::wstring& value)
    {
        std::vector<wchar_t> buffer(value.begin(), value.end());
        buffer.push_back(L'\0');
        return buffer;
    }

    bool RpcCallGetCurrentUser(RPC_BINDING_HANDLE bindingHandle, long* isAuthenticated, long userNameBufferLength, wchar_t* userNameBuffer, long* statusCode)
    {
        long localStatus = ERROR_GEN_FAILURE;
        bool success = false;

        RpcTryExcept
        {
            localStatus = RpcGetCurrentUser(bindingHandle, isAuthenticated, userNameBufferLength, userNameBuffer);
            success = true;
        }
            RpcExcept(1)
        {
            success = false;
        }
        RpcEndExcept;

        if (statusCode != nullptr)
        {
            *statusCode = localStatus;
        }

        return success;
    }

    bool RpcCallLogin(RPC_BINDING_HANDLE bindingHandle,
        wchar_t* username,
        wchar_t* password,
        long errorMessageBufferLength,
        wchar_t* errorMessageBuffer,
        long* statusCode)
    {
        long localStatus = ERROR_GEN_FAILURE;
        bool success = false;

        RpcTryExcept
        {
            localStatus = RpcLogin(bindingHandle, username, password, errorMessageBufferLength, errorMessageBuffer);
            success = true;
        }
            RpcExcept(1)
        {
            success = false;
        }
        RpcEndExcept;

        if (statusCode != nullptr)
        {
            *statusCode = localStatus;
        }

        return success;
    }

    bool RpcCallLogout(RPC_BINDING_HANDLE bindingHandle, long* statusCode)
    {
        long localStatus = ERROR_GEN_FAILURE;
        bool success = false;

        RpcTryExcept
        {
            localStatus = RpcLogout(bindingHandle);
            success = true;
        }
            RpcExcept(1)
        {
            success = false;
        }
        RpcEndExcept;

        if (statusCode != nullptr)
        {
            *statusCode = localStatus;
        }

        return success;
    }

    bool RpcCallGetLicenseInfo(RPC_BINDING_HANDLE bindingHandle, long* hasLicense, long* isBlocked, long expirationDateBufferLength, wchar_t* expirationDateBuffer, long* statusCode)
    {
        long localStatus = ERROR_GEN_FAILURE;
        bool success = false;

        RpcTryExcept
        {
            localStatus = RpcGetLicenseInfo(bindingHandle, hasLicense, isBlocked, expirationDateBufferLength, expirationDateBuffer);
            success = true;
        }
            RpcExcept(1)
        {
            success = false;
        }
        RpcEndExcept;

        if (statusCode != nullptr)
        {
            *statusCode = localStatus;
        }

        return success;
    }

    bool RpcCallActivateProduct(RPC_BINDING_HANDLE bindingHandle,
        wchar_t* activationCode,
        long errorMessageBufferLength,
        wchar_t* errorMessageBuffer,
        long* statusCode)
    {
        long localStatus = ERROR_GEN_FAILURE;
        bool success = false;

        RpcTryExcept
        {
            localStatus = RpcActivateProduct(bindingHandle, activationCode, errorMessageBufferLength, errorMessageBuffer);
            success = true;
        }
            RpcExcept(1)
        {
            success = false;
        }
        RpcEndExcept;

        if (statusCode != nullptr)
        {
            *statusCode = localStatus;
        }

        return success;
    }
}

bool EnsureServiceRunningAndWait(const wchar_t* serviceName, DWORD timeoutMs)
{
    SC_HANDLE scmHandle = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (scmHandle == nullptr)
    {
        return false;
    }

    SC_HANDLE serviceHandle = OpenServiceW(
        scmHandle,
        serviceName,
        SERVICE_QUERY_STATUS | SERVICE_START);

    if (serviceHandle == nullptr)
    {
        CloseServiceHandle(scmHandle);
        return false;
    }

    SERVICE_STATUS_PROCESS status = {};
    if (!QueryServiceStatusProcess(serviceHandle, status))
    {
        CloseServiceHandle(serviceHandle);
        CloseServiceHandle(scmHandle);
        return false;
    }

    if (status.dwCurrentState == SERVICE_RUNNING)
    {
        CloseServiceHandle(serviceHandle);
        CloseServiceHandle(scmHandle);
        return true;
    }

    if (status.dwCurrentState == SERVICE_STOPPED)
    {
        if (!StartServiceW(serviceHandle, 0, nullptr) && GetLastError() != ERROR_SERVICE_ALREADY_RUNNING)
        {
            CloseServiceHandle(serviceHandle);
            CloseServiceHandle(scmHandle);
            return false;
        }
    }

    const bool result = WaitForRunningState(serviceHandle, timeoutMs);

    CloseServiceHandle(serviceHandle);
    CloseServiceHandle(scmHandle);

    return result;
}

bool IsStartedByService(const wchar_t* serviceName)
{
    const DWORD parentProcessId = GetParentProcessId();
    const DWORD serviceProcessId = QueryServiceProcessId(serviceName);

    return parentProcessId != 0 && serviceProcessId != 0 && parentProcessId == serviceProcessId;
}

bool RequestServiceStop()
{
    RPC_BINDING_HANDLE bindingHandle = nullptr;
    bool success = false;

    if (!CreateServiceBinding(bindingHandle))
    {
        return false;
    }

    RpcTryExcept
    {
        RpcStopService(bindingHandle);
        success = true;
    }
        RpcExcept(1)
    {
        success = false;
    }
    RpcEndExcept;

    RpcBindingFree(&bindingHandle);

    return success;
}

bool GetCurrentUserInfo(ServiceUserInfo& info)
{
    info = {};

    RPC_BINDING_HANDLE bindingHandle = nullptr;
    if (!CreateServiceBinding(bindingHandle))
    {
        return false;
    }

    wchar_t userNameBuffer[256] = {};
    long authenticated = 0;
    long statusCode = ERROR_GEN_FAILURE;

    const bool success = RpcCallGetCurrentUser(bindingHandle,
        &authenticated,
        static_cast<long>(ARRAYSIZE(userNameBuffer)),
        userNameBuffer,
        &statusCode);

    RpcBindingFree(&bindingHandle);

    if (!success)
    {
        return false;
    }

    info.statusCode = static_cast<DWORD>(statusCode);
    info.authenticated = authenticated != 0;
    info.username = userNameBuffer;
    return true;
}

bool RequestLogin(const std::wstring& username, const std::wstring& password, DWORD& statusCode, std::wstring& errorMessage)
{
    statusCode = ERROR_GEN_FAILURE;
    errorMessage.clear();

    RPC_BINDING_HANDLE bindingHandle = nullptr;
    if (!CreateServiceBinding(bindingHandle))
    {
        return false;
    }

    std::vector<wchar_t> userBuffer = MakeMutableStringBuffer(username);
    std::vector<wchar_t> passwordBuffer = MakeMutableStringBuffer(password);
    wchar_t errorBuffer[2048] = {};

    long rpcStatus = ERROR_GEN_FAILURE;
    const bool success = RpcCallLogin(bindingHandle,
        userBuffer.data(),
        passwordBuffer.data(),
        static_cast<long>(ARRAYSIZE(errorBuffer)),
        errorBuffer,
        &rpcStatus);

    RpcBindingFree(&bindingHandle);

    statusCode = static_cast<DWORD>(rpcStatus);
    errorMessage = errorBuffer;
    return success;
}

bool RequestLogout(DWORD& statusCode)
{
    statusCode = ERROR_GEN_FAILURE;

    RPC_BINDING_HANDLE bindingHandle = nullptr;
    if (!CreateServiceBinding(bindingHandle))
    {
        return false;
    }

    long rpcStatus = ERROR_GEN_FAILURE;
    const bool success = RpcCallLogout(bindingHandle, &rpcStatus);

    RpcBindingFree(&bindingHandle);

    statusCode = static_cast<DWORD>(rpcStatus);
    return success;
}

bool GetCurrentLicenseInfo(ServiceLicenseInfo& info)
{
    info = {};

    RPC_BINDING_HANDLE bindingHandle = nullptr;
    if (!CreateServiceBinding(bindingHandle))
    {
        return false;
    }

    wchar_t expirationBuffer[128] = {};
    long hasLicense = 0;
    long isBlocked = 1;
    long statusCode = ERROR_GEN_FAILURE;

    const bool success = RpcCallGetLicenseInfo(bindingHandle,
        &hasLicense,
        &isBlocked,
        static_cast<long>(ARRAYSIZE(expirationBuffer)),
        expirationBuffer,
        &statusCode);

    RpcBindingFree(&bindingHandle);

    if (!success)
    {
        return false;
    }

    info.statusCode = static_cast<DWORD>(statusCode);
    info.hasLicense = hasLicense != 0;
    info.blocked = isBlocked != 0;
    info.expirationDate = expirationBuffer;
    return true;
}

bool RequestProductActivation(const std::wstring& activationCode, DWORD& statusCode, std::wstring& errorMessage)
{
    statusCode = ERROR_GEN_FAILURE;
    errorMessage.clear();

    RPC_BINDING_HANDLE bindingHandle = nullptr;
    if (!CreateServiceBinding(bindingHandle))
    {
        return false;
    }

    std::vector<wchar_t> activationBuffer = MakeMutableStringBuffer(activationCode);
    wchar_t errorBuffer[2048] = {};

    long rpcStatus = ERROR_GEN_FAILURE;
    const bool success = RpcCallActivateProduct(bindingHandle,
        activationBuffer.data(),
        static_cast<long>(ARRAYSIZE(errorBuffer)),
        errorBuffer,
        &rpcStatus);

    RpcBindingFree(&bindingHandle);

    statusCode = static_cast<DWORD>(rpcStatus);
    errorMessage = errorBuffer;
    return success;
}

void SaveApplicationPathForService()
{
    wchar_t modulePath[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, modulePath, MAX_PATH) == 0)
    {
        return;
    }

    const std::wstring path = ExpandPath(kApplicationPathFile);
    if (path.empty())
    {
        return;
    }

    std::wofstream file(path, std::ios::trunc);
    if (!file.is_open())
    {
        return;
    }

    file << modulePath;
}