#pragma once

#include "framework.h"

#define WM_TRAYICON (WM_APP + 1)

bool AddTrayIcon(HWND hWnd);
void RemoveTrayIcon(HWND hWnd);
void ShowTrayMenu(HWND hWnd);
void ShowMainWindowFromTray(HWND hWnd);
void HideMainWindowToTray(HWND hWnd);
bool StartWithHiddenWindow(LPWSTR lpCmdLine);
UINT GetTaskbarCreatedMessage();
