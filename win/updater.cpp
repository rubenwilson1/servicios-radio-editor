// Auto-updater implementation. Own code, wininet only. Worker threads never touch the UI;
// they PostMessage announcements to the main window, which speaks them via say().
#include "updater.h"
#include <wininet.h>
#include <cstdlib>
#include <string>
#include <thread>
namespace sre {
static const wchar_t* kVersionUrl = L"https://github.com/rubenwilson1/servicios-radio-editor/releases/download/dev/version.txt";
static const wchar_t* kSetupUrl = L"https://github.com/rubenwilson1/servicios-radio-editor/releases/download/dev/ServiciosRadioEditor-Setup.exe";
volatile bool g_update_available = false;
static HWND g_main = 0;
static std::string g_remote_id;  // version.txt of the build waiting to be installed

static void announce(const std::string& s) { if (g_main) PostMessageW(g_main, WM_UPD_ANNOUNCE, 0, (LPARAM) new std::string(s)); }
static std::string http_get(const wchar_t* url) {
  HINTERNET h = InternetOpenW(L"ServiciosRadioEditor", INTERNET_OPEN_TYPE_PRECONFIG, 0, 0, 0);
  if (!h) return "";
  HINTERNET u = InternetOpenUrlW(h, url, 0, 0, INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE, 0);
  std::string out;
  if (u) { char buf[4096]; DWORD n = 0; while (InternetReadFile(u, buf, sizeof buf, &n) && n) out.append(buf, n); InternetCloseHandle(u); }
  InternetCloseHandle(h);
  while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back();
  return out;
}
// Binary download with the cache bypassed: URLDownloadToFile can serve the OLD installer from the
// WinINet cache because the release URL never changes, which is exactly the "always the same version" bug.
static bool http_download(const wchar_t* url, const std::wstring& path) {
  HINTERNET h = InternetOpenW(L"ServiciosRadioEditor", INTERNET_OPEN_TYPE_PRECONFIG, 0, 0, 0);
  if (!h) return false;
  HINTERNET u = InternetOpenUrlW(h, url, 0, 0, INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE, 0);
  bool ok = false;
  if (u) { HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) { char buf[16384]; DWORD n = 0; ok = true;
      while (InternetReadFile(u, buf, sizeof buf, &n) && n) { DWORD w = 0; if (!WriteFile(f, buf, n, &w, nullptr) || w != n) { ok = false; break; } }
      CloseHandle(f); }
    InternetCloseHandle(u); }
  InternetCloseHandle(h);
  return ok;
}
static void check(bool manual) {
  std::string remote = http_get(kVersionUrl);
  if (remote.empty()) { if (manual) announce("No se pudo buscar actualizaciones; inténtalo más tarde"); return; }
  if (remote != SRE_BUILD_ID) { g_update_available = true; g_remote_id = remote; announce("Hay una nueva versión. Pulsa Control U para actualizar"); return; }
  g_update_available = false; if (manual) announce("El programa ya está actualizado");
}
void updater_check_async(HWND main, bool manual) { g_main = main; std::thread(check, manual).detach(); }
void updater_install_async(HWND main) {
  g_main = main;
  std::thread([] {
    wchar_t tmp[MAX_PATH]; DWORD n = GetTempPathW(MAX_PATH, tmp); if (!n || n >= MAX_PATH) { announce("No se pudo descargar la actualización"); return; }
    std::string id = g_remote_id.empty() ? "nueva" : g_remote_id.substr(0, 8);
    std::wstring dst = std::wstring(tmp, n) + L"ServiciosRadioEditor-Setup-" + std::wstring(id.begin(), id.end()) + L".exe";
    DeleteFileW(dst.c_str());
    announce("Descargando la nueva versión, espera un momento");
    if (!http_download(kSetupUrl, dst)) { announce("No se pudo descargar la actualización; inténtalo más tarde"); return; }
    announce("Descargada. Actualizando en silencio; el programa se cierra y vuelve a abrirse solo");
    // Silent Inno install: no wizard, no dialogs, no restart; the [Run] section relaunches the app when done.
    HINSTANCE r = ShellExecuteW(nullptr, L"open", dst.c_str(), L"/VERYSILENT /SUPPRESSMSGBOXES /NORESTART", 0, SW_HIDE);
    if ((intptr_t)r <= 32) { announce("No se pudo abrir el instalador descargado"); return; }
    Sleep(500);
    if (g_main) PostMessageW(g_main, WM_UPD_QUIT, 0, 0);
  }).detach();
}
}
