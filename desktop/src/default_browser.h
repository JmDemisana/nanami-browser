#pragma once

#include <windows.h>

// Registers Nanami Browser under HKCU (no admin rights required) so Windows 10/11
// lists it under Settings -> Apps -> Default apps -> Web browser.
bool RegisterDefaultBrowserHKCU();

// Ensures HKCU registration is up to date and opens Windows Default Apps settings.
void OpenDefaultAppsSettings(HWND owner);
