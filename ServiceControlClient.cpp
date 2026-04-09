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
    RPC_WSTR stringBinding = nullptr;
    RPC_BINDING_HANDLE bindingHandle = nullptr;
    bool success = false;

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

    if (status != RPC_S_OK)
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
