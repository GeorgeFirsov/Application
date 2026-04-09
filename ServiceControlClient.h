#pragma once

#include <windows.h>

inline constexpr wchar_t kServiceName[] = L"ZIoVPO_service";
inline constexpr wchar_t kRpcProtocolSequence[] = L"ncalrpc";
inline constexpr wchar_t kRpcEndpoint[] = L"ZIoVPO_ServiceControl";
inline constexpr wchar_t kApplicationPathFile[] = L"%PUBLIC%\\Documents\\ZIoVPO_ApplicationPath.txt";

bool EnsureServiceRunningAndWait(const wchar_t* serviceName, DWORD timeoutMs);
bool IsStartedByService(const wchar_t* serviceName);
bool RequestServiceStop();
void SaveApplicationPathForService();
