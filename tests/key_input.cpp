// Real keystroke test: injects keys with SendInput against the running editor window.
// Ctrl+Right and Alt+Right must move the focused item of the track (item 1 -> item 2),
// and each move must fire EVENT_OBJECT_NAMECHANGE so NVDA re-reads the line instead of
// repeating its cached text.
#include <windows.h>
#include <cstdio>
#include <string>

static int fails = 0;
static bool g_namechange = false;
#define CHECK(c) do { if (!(c)) { fwprintf(stderr, L"CHECK failed at line %d: %hs\n", __LINE__, #c); ++fails; } } while (0)

static void pump_sleep(DWORD ms) {  // out-of-context WinEvent hooks need a message loop
  DWORD end = GetTickCount() + ms;
  while ((int)(GetTickCount() - end) < 0) { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(20); }
}
static void CALLBACK on_event(HWINEVENTHOOK, DWORD ev, HWND, LONG, LONG, DWORD, DWORD) {
  if (ev == EVENT_OBJECT_NAMECHANGE) g_namechange = true;
}

static void press(WORD vk, bool ctrl, bool alt) {
  INPUT in[6] = {}; int n = 0;
  auto dn = [&](WORD k) { in[n].type = INPUT_KEYBOARD; in[n].ki.wVk = k; in[n].ki.dwFlags = 0; ++n; };
  auto up = [&](WORD k) { in[n].type = INPUT_KEYBOARD; in[n].ki.wVk = k; in[n].ki.dwFlags = KEYEVENTF_KEYUP; ++n; };
  if (ctrl) dn(VK_CONTROL);
  if (alt) dn(VK_MENU);
  dn(vk); up(vk);
  if (alt) up(VK_MENU);
  if (ctrl) up(VK_CONTROL);
  SendInput(n, in, sizeof(INPUT));
}

static std::wstring cur_line(HWND lb) {
  int sel = (int)SendMessageW(lb, LB_GETCURSEL, 0, 0);
  if (sel < 0) return L"";
  int len = (int)SendMessageW(lb, LB_GETTEXTLEN, sel, 0);
  std::wstring s(len + 1, L'\0');
  SendMessageW(lb, LB_GETTEXT, sel, (LPARAM)s.data());
  s.resize(len > 0 ? len : 0);
  return s;
}

int wmain(int argc, wchar_t** argv) {
  if (argc < 2) { fwprintf(stderr, L"usage: key_test <exe>\n"); return 2; }
  SetEnvironmentVariableW(L"SRE_NO_UPDATE_CHECK", L"1");  // inherited by the child: no startup announcement races the test
  STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{};
  if (!CreateProcessW(argv[1], nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) { fwprintf(stderr, L"cannot launch\n"); return 2; }
  HWND h = nullptr;
  for (int i = 0; i < 50 && !h; ++i) { pump_sleep(200); h = FindWindowW(L"SreMain", nullptr); }
  CHECK(h != nullptr);
  HWND lb = h ? FindWindowExW(h, nullptr, L"LISTBOX", nullptr) : nullptr;
  CHECK(lb != nullptr);
  HWINEVENTHOOK hook = SetWinEventHook(EVENT_OBJECT_NAMECHANGE, EVENT_OBJECT_NAMECHANGE, nullptr, on_event, pi.dwProcessId, 0, WINEVENT_OUTOFCONTEXT);
  if (lb) {
    ShowWindow(h, SW_RESTORE);
    SetForegroundWindow(h); pump_sleep(300);
    SetFocus(lb); pump_sleep(300);
    std::wstring t0 = cur_line(lb); wprintf(L"start: %s\n", t0.c_str());
    press(VK_RIGHT, true, false); pump_sleep(500);
    std::wstring t1 = cur_line(lb); wprintf(L"ctrl+right x1: %s\n", t1.c_str());
    press(VK_RIGHT, true, false); pump_sleep(500);
    std::wstring t2 = cur_line(lb); wprintf(L"ctrl+right x2: %s\n", t2.c_str());
    CHECK(t1.rfind(L"inicio ", 0) == 0);
    CHECK(t2.rfind(L"inicio ", 0) == 0);
    CHECK(t1 != t2);  // moved from item 1 to item 2
    press(VK_LEFT, false, true); pump_sleep(500);
    std::wstring t3 = cur_line(lb); wprintf(L"alt+left: %s\n", t3.c_str());
    CHECK(t3 == t1);  // Alt+Left returns to item 1 (SYSKEY path)
    press(VK_RIGHT, false, true); pump_sleep(500);
    std::wstring t4 = cur_line(lb); wprintf(L"alt+right: %s\n", t4.c_str());
    CHECK(t4 == t2);  // Alt+Right moves to item 2 again
    pump_sleep(300);
    CHECK(g_namechange);  // NVDA invalidates its cache from this event
  }
  if (hook) UnhookWinEvent(hook);
  if (h) PostMessageW(h, WM_CLOSE, 0, 0);
  pump_sleep(500);
  TerminateProcess(pi.hProcess, 0);
  CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
  if (fails) { fwprintf(stderr, L"%d check(s) failed\n", fails); return 1; }
  wprintf(L"key test OK\n");
  return 0;
}
