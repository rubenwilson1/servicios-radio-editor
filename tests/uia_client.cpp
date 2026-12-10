// Windows-only check: launches the app and reads its UI Automation tree the way a screen reader does.
// The app is one native LISTBOX of tracks (window class SreMain); each row is a UIA ListItem
// whose name is the spoken line, e.g. "Pista 1 de 2: Voz, activada, 2 elementos".
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <uiautomation.h>
#include <cstdio>
#include <string>
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static std::wstring name_of(IUIAutomationElement* e) { BSTR b = nullptr; std::wstring s; if (SUCCEEDED(e->get_CurrentName(&b)) && b) { s = b; SysFreeString(b); } return s; }
static void walk(IUIAutomationTreeWalker* w, IUIAutomationElement* e, int depth) {
  CONTROLTYPEID ct = 0; e->get_CurrentControlType(&ct); RECT r{}; e->get_CurrentBoundingRectangle(&r);
  std::wprintf(L"%*s[%d] \"%s\" rect=(%ld,%ld,%ld,%ld)\n", depth * 2, L"", (int)ct, name_of(e).c_str(), r.left, r.top, r.right, r.bottom);
  IUIAutomationElement* c = nullptr; w->GetFirstChildElement(e, &c);
  while (c) { walk(w, c, depth + 1); IUIAutomationElement* n = nullptr; w->GetNextSiblingElement(c, &n); c->Release(); c = n; }
}
static bool find_named(IUIAutomationTreeWalker* w, IUIAutomationElement* e, const std::wstring& nm, IUIAutomationElement** out) {
  if (name_of(e) == nm) { e->AddRef(); *out = e; return true; }
  IUIAutomationElement* c = nullptr; w->GetFirstChildElement(e, &c);
  while (c) { if (find_named(w, c, nm, out)) { c->Release(); return true; } IUIAutomationElement* n = nullptr; w->GetNextSiblingElement(c, &n); c->Release(); c = n; }
  return false;
}
static bool find_prefix(IUIAutomationTreeWalker* w, IUIAutomationElement* e, const std::wstring& pfx, IUIAutomationElement** out) {
  if (name_of(e).find(pfx) == 0) { e->AddRef(); *out = e; return true; }
  IUIAutomationElement* c = nullptr; w->GetFirstChildElement(e, &c);
  while (c) { if (find_prefix(w, c, pfx, out)) { c->Release(); return true; } IUIAutomationElement* n = nullptr; w->GetNextSiblingElement(c, &n); c->Release(); c = n; }
  return false;
}
int wmain(int argc, wchar_t** argv) {
  std::wstring exe = argc > 1 ? argv[1] : L"servicios_radio_editor.exe";
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  SetEnvironmentVariableW(L"SRE_NO_UPDATE_CHECK", L"1");  // inherited by the child: no startup announcement races the test
  STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{};
  std::wstring cmd = L"\"" + exe + L"\""; CHECK(CreateProcessW(nullptr, &cmd[0], 0, 0, FALSE, 0, 0, 0, &si, &pi));
  HWND h = nullptr; for (int i = 0; i < 100 && !h; ++i) { Sleep(100); h = FindWindowW(L"SreMain", nullptr); }
  CHECK(h != nullptr); if (!h) return 1;
  IUIAutomation* ua = nullptr; CHECK(SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation), 0, CLSCTX_INPROC_SERVER, __uuidof(IUIAutomation), (void**)&ua)));
  IUIAutomationElement* root = nullptr; CHECK(SUCCEEDED(ua->ElementFromHandle(h, &root)));
  IUIAutomationTreeWalker* w = nullptr; ua->get_RawViewWalker(&w);
  walk(w, root, 0);
  const wchar_t* expect[] = {L"Pista 1 de 2: Voz", L"Pista 2 de 2: M\u00FAsica"};
  for (auto n : expect) { IUIAutomationElement* e = nullptr; bool ok = find_prefix(w, root, n, &e); std::wprintf(L"%s: %s\n", n, ok ? L"found" : L"MISSING"); CHECK(ok);
    if (ok) { RECT r{}; e->get_CurrentBoundingRectangle(&r); CHECK(r.right > r.left && r.bottom > r.top); CONTROLTYPEID ct = 0; e->get_CurrentControlType(&ct); CHECK(ct == UIA_ListItemControlTypeId); e->Release(); } }
  // Menu bar: Archivo, Edición, Efectos, Controles must be reachable the way a screen reader sees them.
  const wchar_t* menus[] = {L"Archivo", L"Edición", L"Efectos", L"Controles"};
  for (auto n : menus) { IUIAutomationElement* e = nullptr; bool ok = find_named(w, root, n, &e); std::wprintf(L"menu %s: %s\n", n, ok ? L"found" : L"MISSING"); CHECK(ok);
    if (ok) { CONTROLTYPEID ct = 0; e->get_CurrentControlType(&ct); CHECK(ct == UIA_MenuItemControlTypeId); e->Release(); } }
  // Item change: Right arrow on the listbox rewrites the line to the item's times ("inicio ..., duración ...").
  HWND lb = FindWindowExW(h, nullptr, L"LISTBOX", nullptr); CHECK(lb != nullptr);
  if (lb) { PostMessageW(lb, WM_KEYDOWN, VK_RIGHT, 0);
    bool ok = false;
    for (int i = 0; i < 20 && !ok; ++i) { Sleep(150);
      wchar_t buf[512] = {}; int sel = (int)SendMessageW(lb, LB_GETCURSEL, 0, 0);
      SendMessageW(lb, LB_GETTEXT, sel >= 0 ? sel : 0, (LPARAM)buf);
      std::wprintf(L"line after key (try %d): %s\n", i, buf);
      IUIAutomationElement* root2 = nullptr;
      if (SUCCEEDED(ua->ElementFromHandle(h, &root2)) && root2) { IUIAutomationElement* e = nullptr; ok = find_prefix(w, root2, L"inicio ", &e); if (ok) e->Release(); root2->Release(); } }
    std::wprintf(L"item change: %s\n", ok ? L"found" : L"MISSING"); CHECK(ok);
    if (!ok) { IUIAutomationElement* root3 = nullptr; if (SUCCEEDED(ua->ElementFromHandle(h, &root3)) && root3) { walk(w, root3, 0); root3->Release(); } } }
  TerminateProcess(pi.hProcess, 0); CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
  std::printf(fails ? "UIA TEST FAILED %d\n" : "UIA TEST OK\n", fails); return fails ? 1 : 0;
}
