// Servicios Radio Editor: one standard list box with real focus (NVDA reads it natively).
// Up/Down = track. Left/Right = item inside the track. Enter = track active for editing (like Audacity).
// M = mute. Space = play/pause. R = record. Ctrl+C/X/V/Del/Z/Y = edit on all active tracks.
// Ctrl+E = effects of the focused item (Ctrl+Shift+E = of the whole track). Ctrl+D = offline processes.
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <shellapi.h>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>
#include "../core/a11y_tree.h"
#include "../core/audio.h"
#include "../core/audio_io.h"
#include "../core/editor.h"
#include "fx_ui.h"
#include <commctrl.h>
using namespace tk;

static SharedModel g_m; static Editor g_e(g_m); static Engine g_eng(g_m); static AudioIO g_io;
static HWND g_hwnd, g_lt, g_lbl1;
static std::vector<int> g_ci;  // current item per track (-1 none)
static bool g_item_only = false;  // left/right: read only the item (no track name/number)
static std::string g_msg;      // one-shot spoken prefix, read with the next line
static bool g_rec = false; static std::vector<float> g_rl, g_rr; static double g_rec_start = 0; static int g_rec_track = 0, g_rec_n = 0;

static std::wstring W(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, 0, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n); w.resize(n ? n - 1 : 0); return w; }
static Project snap() { return g_m.read([](const Project& p) { return p; }); }
static double playhead() { return (double)g_eng.position() / kRate; }

static std::wstring track_text(const Project& p, int i) {
  const Track& t = p.tracks[i]; int c = i < (int)g_ci.size() ? g_ci[i] : -1;
  std::string s;
  if (g_item_only && c >= 0 && c < (int)t.items.size()) { const Item& it = t.items[c];
    return W("inicio " + fmt_time(it.start) + ", duración " + fmt_time(it.length)); }
  if (!g_msg.empty() && i == p.cur_track) s = g_msg + ". ";
  s += "Pista " + std::to_string(i + 1) + " de " + std::to_string(p.tracks.size()) + ": " + t.name +
    (t.armed ? ", activada" : ", no activada") + (t.mute ? ", silenciada" : "");
  if (t.items.empty()) s += ", sin elementos";
  else if (c < 0 || c >= (int)t.items.size()) s += ", " + std::to_string(t.items.size()) + (t.items.size() == 1 ? " elemento" : " elementos");
  else { const Item& it = t.items[c];
    s += ", elemento " + std::to_string(c + 1) + " de " + std::to_string(t.items.size()) + ": " + it.name +
         ", inicio " + fmt_time(it.start) + ", duración " + fmt_time(it.length); }
  return W(s);
}
static void fill_all() {
  Project p = snap(); SendMessageW(g_lt, WM_SETREDRAW, FALSE, 0); SendMessageW(g_lt, LB_RESETCONTENT, 0, 0);
  for (int i = 0; i < (int)p.tracks.size(); ++i) SendMessageW(g_lt, LB_ADDSTRING, 0, (LPARAM)track_text(p, i).c_str());
  SendMessageW(g_lt, LB_SETCURSEL, p.cur_track, 0); SendMessageW(g_lt, WM_SETREDRAW, TRUE, 0);
}
// Rewrite the line (with the pending message) and keep it selected so NVDA reads it again.
static void say(const std::string& msg) {
  int c = (int)SendMessageW(g_lt, LB_GETCURSEL, 0, 0); if (c < 0) c = 0;
  g_msg = msg; g_m.edit([&](Project& p) { p.cur_track = c; if (c < (int)g_ci.size()) p.cur_item = g_ci[c]; });
  Project p = snap(); if (c >= (int)p.tracks.size()) return;
  SendMessageW(g_lt, WM_SETREDRAW, FALSE, 0);
  SendMessageW(g_lt, LB_DELETESTRING, c, 0); SendMessageW(g_lt, LB_INSERTSTRING, c, (LPARAM)track_text(p, c).c_str());
  SendMessageW(g_lt, LB_SETCURSEL, c, 0); SendMessageW(g_lt, WM_SETREDRAW, TRUE, 0);
  g_msg.clear(); NotifyWinEvent(EVENT_OBJECT_FOCUS, g_lt, OBJID_CLIENT, c + 1);
}
static void clamp_ci() { Project p = snap(); g_ci.resize(p.tracks.size(), -1);
  for (size_t i = 0; i < p.tracks.size(); ++i) { int n = (int)p.tracks[i].items.size(); if (g_ci[i] >= n) g_ci[i] = n - 1; } }

static bool clipboard_files(std::vector<std::wstring>& out) {
  if (!OpenClipboard(g_hwnd)) return false;
  HANDLE h = GetClipboardData(CF_HDROP); if (h) { HDROP d = (HDROP)h; UINT n = DragQueryFileW(d, 0xFFFFFFFF, 0, 0);
    for (UINT i = 0; i < n; ++i) { UINT len = DragQueryFileW(d, i, 0, 0); std::wstring s(len + 1, 0); DragQueryFileW(d, i, &s[0], len + 1); s.resize(len); out.push_back(s); } }
  CloseClipboard(); return !out.empty();
}
static std::string narrow(const std::wstring& w) { int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, 0, 0, 0, 0); std::string s(n, 0); WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, &s[0], n, 0, 0); s.resize(n ? n - 1 : 0); return s; }
static std::string import_files(int c, const std::vector<std::wstring>& files) {
  double at = playhead(); int ok = 0; std::string err;
  for (auto& f : files) {
    auto src = std::make_shared<Source>(); std::string e; std::string path = narrow(f);
    if (!read_wav(path, *src, &e)) { err = "No se pudo importar " + path.substr(path.find_last_of("\\/") + 1) + ": " + e; continue; }
    double len = (double)src->frames() / kRate; std::string name = path.substr(path.find_last_of("\\/") + 1);
    int id = g_m.add_source(src); Item it; it.name = name; it.start = at; it.length = len; it.source = id;
    g_m.edit([&](Project& p) { p.tracks[c].items.push_back(it); }); at += len; ++ok; }
  clamp_ci(); if (ok) g_ci[c] = (int)snap().tracks[c].items.size() - 1;
  return ok ? "Importados " + std::to_string(ok) + (ok == 1 ? " archivo" : " archivos") + (err.empty() ? "" : ". " + err) : (err.empty() ? "No hay archivos" : err);
}
static void stop_recording() {
  g_io.stop_capture(); std::vector<float> l, r; g_io.drain_capture(l, r); g_rl.insert(g_rl.end(), l.begin(), l.end()); g_rr.insert(g_rr.end(), r.begin(), r.end());
  g_rec = false; KillTimer(g_hwnd, 1);
  if (g_rl.empty()) { say("Grabación vacía"); return; }
  auto src = std::make_shared<Source>(); src->l = std::move(g_rl); src->r = std::move(g_rr); g_rl.clear(); g_rr.clear();
  Item it; it.name = "Grabación " + std::to_string(++g_rec_n); it.start = g_rec_start; it.length = (double)src->frames() / kRate; it.source = g_m.add_source(src);
  int c = g_rec_track; g_m.edit([&](Project& p) { p.tracks[c].items.push_back(it); }); clamp_ci(); g_ci[c] = (int)snap().tracks[c].items.size() - 1;
  say("Grabación terminada, " + fmt_time(it.length));
}

static WNDPROC g_oldlb;
static LRESULT CALLBACK LbProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_KEYDOWN) {
    bool ctrl = GetKeyState(VK_CONTROL) & 0x8000;
    int c = (int)SendMessageW(g_lt, LB_GETCURSEL, 0, 0); if (c < 0) c = 0;
    Project p = snap(); if (p.tracks.empty()) return 0; if (c >= (int)p.tracks.size()) c = (int)p.tracks.size() - 1;
    clamp_ci(); int it = g_ci[c]; bool armed = p.tracks[c].armed;
    auto need_armed = [&]() { if (!armed) { say("La pista no está activada, no se cambia nada"); return false; } return true; };
    auto need_item = [&]() { if (it < 0 || it >= (int)p.tracks[c].items.size()) { say("No hay elemento seleccionado"); return false; } return true; };
    if (w == VK_RETURN) { g_m.edit([&](Project& q) { q.tracks[c].armed = !q.tracks[c].armed; }); say(armed ? "Pista no activada" : "Pista activada"); return 0; }
    if (w == 'M' && !ctrl) { g_m.edit([&](Project& q) { q.tracks[c].mute = !q.tracks[c].mute; }); say(p.tracks[c].mute ? "Pista con sonido" : "Pista silenciada"); return 0; }
    if (w == VK_SPACE) { if (g_eng.playing()) { g_eng.pause(); say("Pausa en " + fmt_time(playhead())); } else { g_eng.play(); say("Reproduciendo"); } return 0; }
    if (w == 'R' && !ctrl) {
      if (g_rec) { stop_recording(); return 0; }
      if (!need_armed()) return 0;
      g_rl.clear(); g_rr.clear(); g_rec_start = playhead(); g_rec_track = c;
      if (!g_io.start_capture()) { say("No se pudo grabar: " + g_io.error()); return 0; }
      g_rec = true; SetTimer(g_hwnd, 1, 100, 0); say("Grabando en la pista " + std::to_string(c + 1)); return 0; }
    if (w == VK_HOME) { g_eng.seek(0); say("Posición cero"); return 0; }
    if (w == VK_END) { g_eng.seek((int64_t)(project_length(p) * kRate)); say("Final, " + fmt_time(playhead())); return 0; }
    // Edits apply to every armed track (Rubén's rule), one item per track: its current item.
    auto armed_sel = [&]() { std::vector<std::pair<int, int>> sel;
      for (int t = 0; t < (int)p.tracks.size(); ++t)
        if (p.tracks[t].armed && t < (int)g_ci.size() && g_ci[t] >= 0 && g_ci[t] < (int)p.tracks[t].items.size()) sel.push_back({t, g_ci[t]});
      return sel; };
    auto any_armed = [&]() { for (auto& t : p.tracks) if (t.armed) return true; return false; };
    auto need_edit = [&]() { if (!any_armed()) { say("No hay pistas activadas, no se cambia nada"); return false; }
      if (armed_sel().empty()) { say("No hay elementos en las pistas activadas"); return false; } return true; };
    if (ctrl && w == 'E') {  // effects of the focused item; Ctrl+Shift+E = effects of the whole track
      bool shift = GetKeyState(VK_SHIFT) & 0x8000;
      int item = (!shift && it >= 0 && it < (int)p.tracks[c].items.size()) ? it : -1;
      sre::fx_chain_dialog(g_hwnd, g_m, c, item); fill_all(); say(""); return 0; }
    if (ctrl && w == 'D') {  // offline processes on the current item of every armed track
      std::string r = sre::process_dialog(g_hwnd, g_m, g_e, armed_sel()); clamp_ci(); fill_all();
      say(r); return 0; }
    if (ctrl && w == 'C') { if (need_edit()) say(g_e.copy_multi(armed_sel())); return 0; }
    if (ctrl && w == 'X') { if (need_edit()) { std::string r = g_e.cut_multi(armed_sel()); clamp_ci(); say(r); } return 0; }
    if (w == VK_DELETE) { if (need_edit()) { std::string r = g_e.remove_multi(armed_sel()); clamp_ci(); say(r); } return 0; }
    if (ctrl && w == 'V') {
      std::vector<std::wstring> files;
      if (clipboard_files(files)) { if (!need_armed()) return 0; say(import_files(c, files)); return 0; }
      std::vector<bool> armed_flags; for (auto& t : p.tracks) armed_flags.push_back(t.armed);
      std::string r = g_e.paste_multi(playhead(), armed_flags); clamp_ci();
      if (!r.empty() && c < (int)snap().tracks.size() && !snap().tracks[c].items.empty()) g_ci[c] = (int)snap().tracks[c].items.size() - 1;
      say(r.empty() ? "No hay nada que pegar o las pistas de origen no están activadas" : r); return 0; }
    if (ctrl && w == 'Z') { say(g_e.undo()); clamp_ci(); return 0; }
    if (ctrl && w == 'Y') { say(g_e.redo()); clamp_ci(); return 0; }
    if (w == VK_LEFT || w == VK_RIGHT) {
      int n = (int)p.tracks[c].items.size();
      int d = w == VK_RIGHT ? (it < 0 ? 0 : it + 1) : (it < 0 ? -1 : it - 1);
      if (n == 0 || d < 0 || d >= n) { MessageBeep(MB_OK); return 0; }
      g_ci[c] = d; g_item_only = true; say(""); g_item_only = false; return 0; }
  }
  if (m == WM_CHAR) return 0;
  if (m == WM_GETDLGCODE) return DLGC_WANTALLKEYS;
  return CallWindowProcW(g_oldlb, h, m, w, l);
}
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  switch (m) {
    case WM_SIZE: { int W_ = LOWORD(l), H_ = HIWORD(l);
      MoveWindow(g_lbl1, 8, 4, W_ - 16, 20, TRUE); MoveWindow(g_lt, 8, 26, W_ - 16, H_ - 34, TRUE); return 0; }
    case WM_SETFOCUS: SetFocus(g_lt); return 0;
    case WM_TIMER: if (g_rec) { std::vector<float> a, b; g_io.drain_capture(a, b); g_rl.insert(g_rl.end(), a.begin(), a.end()); g_rr.insert(g_rr.end(), b.begin(), b.end()); } return 0;
    case WM_COMMAND:
      if (HIWORD(w) == LBN_SELCHANGE && (HWND)l == g_lt) { int s = (int)SendMessageW(g_lt, LB_GETCURSEL, 0, 0); if (s >= 0) g_m.edit([&](Project& p) { p.cur_track = s; }); }
      return 0;
    case WM_DESTROY: if (g_rec) g_io.stop_capture(); g_io.stop_playback(); PostQuitMessage(0); return 0;
  }
  return DefWindowProc(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR, int show) {
  g_m.edit([](Project& p) { p.tracks = {{"Voz", false, false, {{"Intro", 0, 12.5, false}, {"Entrevista", 15, 125.5, false}}}, {"Música", false, false, {{"Cortinilla", 2, 8, false}}}}; });
  g_ci.assign(2, -1);
  WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.hInstance = hi; wc.lpszClassName = L"SreMain"; wc.hCursor = LoadCursor(0, IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); RegisterClassW(&wc);
  g_hwnd = CreateWindowExW(WS_EX_CONTROLPARENT, L"SreMain", L"Servicios Radio Editor", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 800, 400, 0, 0, hi, 0);
  g_lbl1 = CreateWindowW(L"STATIC", L"Pistas", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, g_hwnd, 0, hi, 0);
  g_lt = CreateWindowW(L"LISTBOX", L"Pistas", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0, 0, 10, 10, g_hwnd, (HMENU)101, hi, 0);
  g_oldlb = (WNDPROC)SetWindowLongPtrW(g_lt, GWLP_WNDPROC, (LONG_PTR)LbProc);
  { INITCOMMONCONTROLSEX ic{sizeof ic, ICC_BAR_CLASSES}; InitCommonControlsEx(&ic); }
  fill_all(); g_io.start_playback(g_eng);
  ShowWindow(g_hwnd, show); SetFocus(g_lt);
  MSG msg; while (GetMessage(&msg, 0, 0, 0)) { if (!IsDialogMessageW(g_hwnd, &msg)) { TranslateMessage(&msg); DispatchMessage(&msg); } }
  return 0;
}
