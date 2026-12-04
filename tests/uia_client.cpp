// Windows-only check: launches the app and reads its UI Automation tree the way a screen reader does.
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
  BSTR help = nullptr; e->get_CurrentHelpText(&help);
  std::wprintf(L"%*s[%d] \"%s\" rect=(%ld,%ld,%ld,%ld) help=\"%s\"\n", depth * 2, L"", (int)ct, name_of(e).c_str(), r.left, r.top, r.right, r.bottom, help ? help : L"");
  if (help) SysFreeString(help);
  IUIAutomationElement* c = nullptr; w->GetFirstChildElement(e, &c);
  while (c) { walk(w, c, depth + 1); IUIAutomationElement* n = nullptr; w->GetNextSiblingElement(c, &n); c->Release(); c = n; }
}
static bool find_named(IUIAutomationTreeWalker* w, IUIAutomationElement* e, const std::wstring& nm, IUIAutomationElement** out) {
  if (name_of(e) == nm) { e->AddRef(); *out = e; return true; }
  IUIAutomationElement* c = nullptr; w->GetFirstChildElement(e, &c);
  while (c) { if (find_named(w, c, nm, out)) { c->Release(); return true; } IUIAutomationElement* n = nullptr; w->GetNextSiblingElement(c, &n); c->Release(); c = n; }
  return false;
}
int wmain(int argc, wchar_t** argv) {
  std::wstring exe = argc > 1 ? argv[1] : L"m0.exe";
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{};
  std::wstring cmd = L"\"" + exe + L"\""; CHECK(CreateProcessW(nullptr, &cmd[0], 0, 0, FALSE, 0, 0, 0, &si, &pi));
  HWND h = nullptr; for (int i = 0; i < 100 && !h; ++i) { Sleep(100); h = FindWindowW(L"TkTimeline", nullptr); }
  CHECK(h != nullptr); if (!h) return 1;
  IUIAutomation* ua = nullptr; CHECK(SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation), 0, CLSCTX_INPROC_SERVER, __uuidof(IUIAutomation), (void**)&ua)));
  IUIAutomationElement* root = nullptr; CHECK(SUCCEEDED(ua->ElementFromHandle(h, &root)));
  IUIAutomationTreeWalker* w = nullptr; ua->get_RawViewWalker(&w);
  walk(w, root, 0);
  const wchar_t* expect[] = {L"Pista 1: Voz", L"Intro", L"Entrevista", L"Pista 2: M\u00FAsica", L"Cortinilla"};
  for (auto n : expect) { IUIAutomationElement* e = nullptr; bool ok = find_named(w, root, n, &e); std::wprintf(L"%s: %s\n", n, ok ? L"found" : L"MISSING"); CHECK(ok);
    if (ok) { RECT r{}; e->get_CurrentBoundingRectangle(&r); CHECK(r.right > r.left && r.bottom > r.top); CONTROLTYPEID ct = 0; e->get_CurrentControlType(&ct); CHECK(ct == UIA_ListItemControlTypeId); e->Release(); } }
  IUIAutomationElement* it = nullptr;
  if (find_named(w, root, L"Entrevista", &it)) { BSTR help = nullptr; it->get_CurrentHelpText(&help); std::wstring s = help ? help : L""; CHECK(s.find(L"2 min 05,5 s") != std::wstring::npos); if (help) SysFreeString(help); it->Release(); }
  TerminateProcess(pi.hProcess, 0); CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
  std::printf(fails ? "UIA TEST FAILED %d\n" : "UIA TEST OK\n", fails); return fails ? 1 : 0;
}
