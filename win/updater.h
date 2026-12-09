#pragma once
// Auto-updater: checks the "dev" prerelease for a newer build (version.txt holds the commit SHA
// baked into the exe as SRE_BUILD_ID). All announcements go to the main window as WM_APP messages,
// which the UI reads through its normal say() path, so NVDA speaks them.
#include <windows.h>
namespace sre {
// Message ids posted to the main window. lParam of ANNOUNCE is a heap std::string* (main deletes it).
constexpr UINT WM_UPD_ANNOUNCE = WM_APP + 41;
constexpr UINT WM_UPD_QUIT = WM_APP + 42;  // installer launched; the app must exit
// True when a newer build was found. Ctrl+U installs it, or re-checks when false.
extern volatile bool g_update_available;
void updater_check_async(HWND main, bool manual);   // manual = announce even when up to date
void updater_install_async(HWND main);              // download Setup to %TEMP%, run it, ask the app to quit
}
