#pragma once

#include <windows.h>

#include <string>

inline constexpr wchar_t kServiceName[] = L"ZIoVPO_service";
inline constexpr wchar_t kRpcProtocolSequence[] = L"ncalrpc";
inline constexpr wchar_t kRpcEndpoint[] = L"ZIoVPO_ServiceControl";
inline constexpr wchar_t kApplicationPathFile[] = L"%PUBLIC%\\Documents\\ZIoVPO_ApplicationPath.txt";

struct ServiceUserInfo
{
    DWORD statusCode = ERROR_GEN_FAILURE;
    bool authenticated = false;
    std::wstring username;
};

struct ServiceLicenseInfo
{
    DWORD statusCode = ERROR_GEN_FAILURE;
    bool hasLicense = false;
    bool blocked = true;
    std::wstring expirationDate;
};

bool EnsureServiceRunningAndWait(const wchar_t* serviceName, DWORD timeoutMs);
bool IsStartedByService(const wchar_t* serviceName);
bool RequestServiceStop();
void SaveApplicationPathForService();

bool GetCurrentUserInfo(ServiceUserInfo& info);
bool RequestLogin(const std::wstring& username, const std::wstring& password, DWORD& statusCode, std::wstring& errorMessage);
bool RequestLogout(DWORD& statusCode);
bool GetCurrentLicenseInfo(ServiceLicenseInfo& info);
bool RequestProductActivation(const std::wstring& activationCode, DWORD& statusCode, std::wstring& errorMessage);