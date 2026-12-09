#pragma once
// Internal: shared dialog classes for the effects UI (fx_ui.cpp, fx_param.cpp).
#include "fx_ui.h"
#include "../core/fx.h"
#include <commctrl.h>
#include <cwctype>
namespace sre {
inline std::wstring W2(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, 0, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n); w.resize(n ? n - 1 : 0); return w; }

// Generic modal window. Subclassed child controls forward WM_KEYDOWN to on_key; Escape closes.
struct Modal {
  HWND hwnd = 0; bool done = false;
  virtual ~Modal() {}
  virtual void build() = 0;
  virtual void on_command(int /*id*/, HWND /*ctl*/) {}
  virtual void on_edit_change(int /*id*/) {}
  virtual void on_key(HWND /*ctl*/, int /*vkey*/, bool /*ctrl*/) {}
  virtual void on_close() { done = true; }
  HWND add(const wchar_t* cls, const std::wstring& text, DWORD style, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowW(cls, text.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, x, y, w, h, hwnd, (HMENU)(intptr_t)id, 0, 0);
    if (!wcscmp(cls, L"LISTBOX") || !wcscmp(cls, TRACKBAR_CLASSW)) {
      SetPropW(c, L"oldproc", (HANDLE)SetWindowLongPtrW(c, GWLP_WNDPROC, (LONG_PTR)SubProc)); SetPropW(c, L"dlg", (HANDLE)this);
    }
    return c;
  }
  static bool is_list(HWND h) { wchar_t b[32]; GetClassNameW(h, b, 32); return !wcscmp(b, L"LISTBOX"); }
  static LRESULT CALLBACK SubProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    Modal* d = (Modal*)GetPropW(h, L"dlg");
    if (m == WM_KEYDOWN && d) {
      if (w == VK_ESCAPE) { d->done = true; return 0; }
      d->on_key(h, (int)w, !!(GetKeyState(VK_CONTROL) & 0x8000));
    }
    if (m == WM_CHAR && is_list(h)) return 0;
    if (m == WM_GETDLGCODE && is_list(h)) return DLGC_WANTALLKEYS | DLGC_WANTARROWS;
    return CallWindowProcW((WNDPROC)GetPropW(h, L"oldproc"), h, m, w, l);
  }
  static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    Modal* d = (Modal*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (m == WM_COMMAND && d) { if (HIWORD(w) == EN_CHANGE) d->on_edit_change(LOWORD(w)); else d->on_command(LOWORD(w), (HWND)l); return 0; }
    if (m == WM_CLOSE && d) { d->on_close(); return 0; }
    return DefWindowProcW(h, m, w, l);
  }
  void run(HWND parent, const std::wstring& title, int w, int h) {
    static bool reg = false;
    if (!reg) { WNDCLASSW wc{}; wc.lpfnWndProc = WndProc; wc.lpszClassName = L"SreModal"; wc.hCursor = LoadCursor(0, IDC_ARROW);
      wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); RegisterClassW(&wc); reg = true; }
    RECT pr{}; GetWindowRect(parent, &pr);
    int x = pr.left + ((pr.right - pr.left) - w) / 2, y = pr.top + ((pr.bottom - pr.top) - h) / 2;
    hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT, L"SreModal", title.c_str(),
      WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, x, y, w, h, parent, 0, 0, 0);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)this);
    build();
    EnableWindow(parent, FALSE);
    MSG msg;
    while (!done && GetMessage(&msg, 0, 0, 0)) { if (!IsDialogMessageW(hwnd, &msg)) { TranslateMessage(&msg); DispatchMessage(&msg); } }
    EnableWindow(parent, TRUE); SetForegroundWindow(parent);
    DestroyWindow(hwnd); hwnd = 0;
  }
};

// Effect chain dialog: list of slots + Añadir / Quitar / Activar / Parámetros / Cerrar.
struct ChainDialog : Modal {
  tk::SharedModel& m; int track, item; HWND list = 0;
  enum { ID_LIST = 100, ID_ADD, ID_DEL, ID_TOGGLE, ID_PARAMS, ID_CLOSE };
  ChainDialog(tk::SharedModel& m_, int t, int i) : m(m_), track(t), item(i) {}
  std::vector<tk::FxSlot>& chain(tk::Project& p) { return item >= 0 ? p.tracks[track].items[item].fx : p.tracks[track].fx; }
  std::string title() {
    return m.read([&](const tk::Project& p) { return item >= 0 ? "Efectos de " + p.tracks[track].items[item].name
                                                               : "Efectos de la pista " + p.tracks[track].name; });
  }
  int count() { return m.read([&](const tk::Project& p) { return (int)(item >= 0 ? p.tracks[track].items[item].fx.size() : p.tracks[track].fx.size()); }); }
  void refill(int sel);
  void build() override;
  int sel() { return (int)SendMessageW(list, LB_GETCURSEL, 0, 0); }
  void on_command(int id, HWND) override;
  void on_key(HWND ctl, int vkey, bool ctrl) override;
  void add_dialog();
  void params_dialog(int slot);  // in fx_param.cpp
};
}
