// Servicios Radio Editor: one standard list box with real focus (NVDA reads it natively).
// Up/Down = track. Left/Right = item inside the track. Enter = track active for editing (like Audacity).
// M = mute. Space = play/pause. R = record. Ctrl+C/X/V/Del/Z/Y = edit on all active tracks.
// Ctrl+E = effects of the focused item (Ctrl+Shift+E = of the whole track). Ctrl+D = offline processes.
// Ctrl+U = update (auto-check at startup; version.txt in the dev release holds the build SHA).
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <commdlg.h>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>
#include <cstdio>
#include <cstring>
#include "../core/a11y_tree.h"
#include "../core/audio.h"
#include "../core/audio_io.h"
#include "../core/editor.h"
#include "fx_ui.h"
#include "updater.h"
#include <commctrl.h>
#include <uiautomation.h>
using namespace tk;

static SharedModel g_m; static Editor g_e(g_m); static Engine g_eng(g_m); static AudioIO g_io;
static HWND g_hwnd, g_lt, g_lbl1;
// Diagnostic log (dev builds): one line per relevant event, on the Desktop so Rubén can find it.
static void diag(const std::string& s) {
  wchar_t desk[MAX_PATH];
  if (FAILED(SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, desk))) return;
  std::wstring path = std::wstring(desk) + L"\\sre_diag.txt";
  HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE) return;
  SYSTEMTIME t; GetLocalTime(&t);
  char hdr[64]; snprintf(hdr, sizeof hdr, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
  DWORD w; WriteFile(f, hdr, (DWORD)strlen(hdr), &w, nullptr); WriteFile(f, s.c_str(), (DWORD)s.size(), &w, nullptr); WriteFile(f, "\r\n", 2, &w, nullptr);
  CloseHandle(f);
}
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
static std::string narrow(const std::wstring& w);
static void say(const std::string& msg) {
  int c = (int)SendMessageW(g_lt, LB_GETCURSEL, 0, 0); if (c < 0) c = 0;
  g_msg = msg; g_m.edit([&](Project& p) { p.cur_track = c; if (c < (int)g_ci.size()) p.cur_item = g_ci[c]; });
  Project p = snap(); if (c >= (int)p.tracks.size()) return;
  std::wstring line = track_text(p, c);
  SendMessageW(g_lt, WM_SETREDRAW, FALSE, 0);
  SendMessageW(g_lt, LB_DELETESTRING, c, 0); SendMessageW(g_lt, LB_INSERTSTRING, c, (LPARAM)line.c_str());
  SendMessageW(g_lt, LB_SETCURSEL, c, 0); SendMessageW(g_lt, WM_SETREDRAW, TRUE, 0);
  diag(std::string("say pista ") + std::to_string(c) + (g_item_only ? " [elemento]: " : " [linea]: ") + narrow(line));
  g_msg.clear();
  // NVDA drops repeated focus events on the same object, so the second Ctrl+Arrow was never spoken
  // as new content. Move the announced focus to the list itself first: the item focus that follows
  // is then a NEW focus change and gets spoken with the fresh text. Name change first so any cache
  // keyed on the item is invalidated too.
  NotifyWinEvent(EVENT_OBJECT_FOCUS, g_lt, OBJID_CLIENT, 0);
  NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, g_lt, OBJID_CLIENT, c + 1);
  NotifyWinEvent(EVENT_OBJECT_SELECTION, g_lt, OBJID_CLIENT, c + 1);
  NotifyWinEvent(EVENT_OBJECT_FOCUS, g_lt, OBJID_CLIENT, c + 1);
}
static void clamp_ci() { Project p = snap(); g_ci.resize(p.tracks.size(), -1);
  for (size_t i = 0; i < p.tracks.size(); ++i) { int n = (int)p.tracks[i].items.size(); if (g_ci[i] >= n) g_ci[i] = n - 1; } }

// --- Announcement A/B test (diagnostic build): 4 mechanisms, unique marker words so we know
// exactly which one NVDA speaks. Each test fires the marker twice ("primera", then "segunda"
// 900 ms later) so we also see whether a repeated announcement on the same object gets through.
static HWND g_sp = nullptr;   // offscreen edit used by mechanism 4
static int g_test_mech = 0;   // mechanism whose second fire is pending (timer 20)
static const UINT T_TEST_SECOND = 20, T_FOCUS_BACK = 21;
static void fire_test(int mech, bool second) {
  static const char* words[4] = {"alfa", "bravo", "charlie", "delta"};
  std::string text = std::string("prueba ") + words[mech - 1] + (second ? " segunda" : " primera");
  diag(std::string("prueba mecanismo ") + std::to_string(mech) + (second ? " segunda" : " primera") + ": " + text);
  int c = (int)SendMessageW(g_lt, LB_GETCURSEL, 0, 0); if (c < 0) c = 0;
  std::wstring wt = W(text);
  if (mech == 1) { say(text); return; }
  if (mech == 2) {
    // Live region: the item line becomes the marker text and we raise a live-region change on it.
    SendMessageW(g_lt, WM_SETREDRAW, FALSE, 0);
    SendMessageW(g_lt, LB_DELETESTRING, c, 0); SendMessageW(g_lt, LB_INSERTSTRING, c, (LPARAM)wt.c_str());
    SendMessageW(g_lt, LB_SETCURSEL, c, 0); SendMessageW(g_lt, WM_SETREDRAW, TRUE, 0);
    NotifyWinEvent(EVENT_OBJECT_LIVEREGIONCHANGED, g_lt, OBJID_CLIENT, c + 1);
    return;
  }
  if (mech == 3) {
    // UIA notification (what NVDA uses for aria-live announcements) on the list's host provider.
    IRawElementProviderSimple* prov = nullptr;
    if (SUCCEEDED(UiaHostProviderFromHwnd(g_lt, &prov)) && prov) {
      BSTR b = SysAllocString(wt.c_str()); BSTR a = SysAllocString(L"sre-prueba");
      HRESULT hr = UiaRaiseNotificationEvent(prov, NotificationKind_ItemAdded, NotificationProcessing_ImportantMostRecent, b, a);
      diag(std::string("prueba uia notify hr=") + std::to_string((long)hr));
      SysFreeString(b); SysFreeString(a); prov->Release();
    } else diag("prueba uia notify: sin proveedor");
    return;
  }
  // Mechanism 4: classic focus bounce to an offscreen read-only edit holding the text.
  SetWindowTextW(g_sp, wt.c_str());
  SetFocus(g_sp);
  SetTimer(g_hwnd, T_FOCUS_BACK, 350, nullptr);
}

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

static void import_dialog();
static void import_dialog_fwd() { import_dialog(); }
static bool handle_action(int w, bool ctrl, bool shift) {
    int c = (int)SendMessageW(g_lt, LB_GETCURSEL, 0, 0); if (c < 0) c = 0;
    Project p = snap(); if (p.tracks.empty()) return true; if (c >= (int)p.tracks.size()) c = (int)p.tracks.size() - 1;
    clamp_ci(); int it = g_ci[c]; bool armed = p.tracks[c].armed;
    auto need_armed = [&]() { if (!armed) { say("La pista no está activada, no se cambia nada"); return false; } return true; };
    auto need_item = [&]() { if (it < 0 || it >= (int)p.tracks[c].items.size()) { say("No hay elemento seleccionado"); return false; } return true; };
    if (w == VK_RETURN) { g_m.edit([&](Project& q) { q.tracks[c].armed = !q.tracks[c].armed; }); say(armed ? "Pista no activada" : "Pista activada"); return true; }
    if (w == 'M' && !ctrl) { g_m.edit([&](Project& q) { q.tracks[c].mute = !q.tracks[c].mute; }); say(p.tracks[c].mute ? "Pista con sonido" : "Pista silenciada"); return true; }
    if (w == VK_SPACE) { if (g_eng.playing()) { g_eng.pause(); say("Pausa en " + fmt_time(playhead())); } else { g_eng.play(); say("Reproduciendo"); } return true; }
    if (w == 'R' && !ctrl) {
      if (g_rec) { stop_recording(); return true; }
      if (!need_armed()) return true;
      g_rl.clear(); g_rr.clear(); g_rec_start = playhead(); g_rec_track = c;
      if (!g_io.start_capture()) { say("No se pudo grabar: " + g_io.error()); return true; }
      g_rec = true; SetTimer(g_hwnd, 1, 100, 0); say("Grabando en la pista " + std::to_string(c + 1)); return true; }
    if (w == VK_HOME) { g_eng.seek(0); say("Posición cero"); return true; }
    if (w == VK_END) { g_eng.seek((int64_t)(project_length(p) * kRate)); say("Final, " + fmt_time(playhead())); return true; }
    // Edits apply to every armed track (Rubén's rule), one item per track: its current item.
    auto armed_sel = [&]() { std::vector<std::pair<int, int>> sel;
      for (int t = 0; t < (int)p.tracks.size(); ++t)
        if (p.tracks[t].armed && t < (int)g_ci.size() && g_ci[t] >= 0 && g_ci[t] < (int)p.tracks[t].items.size()) sel.push_back({t, g_ci[t]});
      return sel; };
    auto any_armed = [&]() { for (auto& t : p.tracks) if (t.armed) return true; return false; };
    auto need_edit = [&]() { if (!any_armed()) { say("No hay pistas activadas, no se cambia nada"); return false; }
      if (armed_sel().empty()) { say("No hay elementos en las pistas activadas"); return false; } return true; };
    if (ctrl && w == 'U') {  // auto-update: install if a new build was found, otherwise re-check
      if (sre::g_update_available) { say("Actualizando"); sre::updater_install_async(g_hwnd); }
      else { say("Buscando actualizaciones"); sre::updater_check_async(g_hwnd, true); }
      return true; }
    if (ctrl && w == 'I') { import_dialog_fwd(); return true; }
    if (ctrl && w == 'E') {  // effects of the focused item; Ctrl+Shift+E = effects of the whole track
      int item = (!shift && it >= 0 && it < (int)p.tracks[c].items.size()) ? it : -1;
      sre::fx_chain_dialog(g_hwnd, g_m, c, item); fill_all(); say(""); return true; }
    if (ctrl && w == 'D') {  // offline processes on the current item of every armed track
      std::string r = sre::process_dialog(g_hwnd, g_m, g_e, armed_sel()); clamp_ci(); fill_all();
      say(r); return true; }
    if (ctrl && w == 'C') { if (need_edit()) say(g_e.copy_multi(armed_sel())); return true; }
    if (ctrl && w == 'X') { if (need_edit()) { std::string r = g_e.cut_multi(armed_sel()); clamp_ci(); say(r); } return true; }
    if (w == VK_DELETE) { if (need_edit()) { std::string r = g_e.remove_multi(armed_sel()); clamp_ci(); say(r); } return true; }
    if (ctrl && w == 'V') {
      std::vector<std::wstring> files;
      if (clipboard_files(files)) { if (!need_armed()) return true; say(import_files(c, files)); return true; }
      std::vector<bool> armed_flags; for (auto& t : p.tracks) armed_flags.push_back(t.armed);
      std::string r = g_e.paste_multi(playhead(), armed_flags); clamp_ci();
      if (!r.empty() && c < (int)snap().tracks.size() && !snap().tracks[c].items.empty()) g_ci[c] = (int)snap().tracks[c].items.size() - 1;
      say(r.empty() ? "No hay nada que pegar o las pistas de origen no están activadas" : r); return true; }
    if (ctrl && w == 'Z') { say(g_e.undo()); clamp_ci(); return true; }
    if (ctrl && w == 'Y') { say(g_e.redo()); clamp_ci(); return true; }
    if (w == VK_LEFT || w == VK_RIGHT) {
      int n = (int)p.tracks[c].items.size();
      int d = w == VK_RIGHT ? (it < 0 ? 0 : it + 1) : (it < 0 ? -1 : it - 1);
      if (n == 0 || d < 0 || d >= n) { diag("elemento SIN CAMBIO pista " + std::to_string(c) + " item " + std::to_string(it) + " de " + std::to_string(n) + " (tope, pitido)"); MessageBeep(MB_OK); return true; }
      diag("elemento pista " + std::to_string(c) + ": " + std::to_string(it) + " -> " + std::to_string(d) + " de " + std::to_string(n));
      g_ci[c] = d; g_item_only = true; say(""); g_item_only = false; return true; }
    return true;
}
// Native open dialog behind Archivo > Importar (NVDA reads it as any file dialog).
static void import_dialog() {
  int c = (int)SendMessageW(g_lt, LB_GETCURSEL, 0, 0); if (c < 0) c = 0;
  Project p = snap(); if (p.tracks.empty()) return;
  if (!p.tracks[c].armed) { say("La pista no está activada, no se importa nada"); return; }
  wchar_t buf[16384] = {0};
  OPENFILENAMEW ofn{sizeof ofn}; ofn.hwndOwner = g_hwnd; ofn.lpstrFilter = L"Audio WAV (*.wav)\0*.wav\0Todos (*.*)\0*.*\0";
  ofn.lpstrFile = buf; ofn.nMaxFile = 16384; ofn.Flags = OFN_FILEMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_EXPLORER; ofn.lpstrTitle = L"Importar archivos WAV";
  if (!GetOpenFileNameW(&ofn)) return;
  std::vector<std::wstring> files;
  wchar_t* s = buf; std::wstring first = s; s += first.size() + 1;
  if (!*s) files.push_back(first);
  else while (*s) { files.push_back(first + L"\\" + s); s += wcslen(s) + 1; }
  say(import_files(c, files));
}
enum MenuId { MI_IMPORT = 1001, MI_EXIT, MI_COPY = 1101, MI_CUT, MI_PASTE, MI_DELETE, MI_UNDO, MI_REDO, MI_PROCESS,
  MI_FX_ITEM = 1201, MI_FX_TRACK, MI_PLAY = 1301, MI_REC, MI_HOME, MI_END, MI_ARM, MI_MUTE, MI_PREV_ITEM, MI_NEXT_ITEM, MI_UPDATE, MI_VERSION,
  MI_TEST1 = 1401, MI_TEST2, MI_TEST3, MI_TEST4 };
// Menu bar: Archivo, Edición, Efectos, Controles. Native menus are read by NVDA with Alt.
static HMENU make_menus() {
  HMENU bar = CreateMenu();
  HMENU a = CreatePopupMenu();
  AppendMenuW(a, MF_STRING, MI_IMPORT, L"&Importar archivos WAV...\tCtrl+I");
  AppendMenuW(a, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(a, MF_STRING, MI_EXIT, L"&Salir\tAlt+F4");
  AppendMenuW(bar, MF_POPUP, (UINT_PTR)a, L"&Archivo");
  HMENU e = CreatePopupMenu();
  AppendMenuW(e, MF_STRING, MI_COPY, L"&Copiar\tCtrl+C");
  AppendMenuW(e, MF_STRING, MI_CUT, L"Cor&tar\tCtrl+X");
  AppendMenuW(e, MF_STRING, MI_PASTE, L"&Pegar\tCtrl+V");
  AppendMenuW(e, MF_STRING, MI_DELETE, L"&Eliminar\tSupr");
  AppendMenuW(e, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(e, MF_STRING, MI_UNDO, L"&Deshacer\tCtrl+Z");
  AppendMenuW(e, MF_STRING, MI_REDO, L"&Rehacer\tCtrl+Y");
  AppendMenuW(e, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(e, MF_STRING, MI_PROCESS, L"&Procesar elemento...\tCtrl+D");
  AppendMenuW(bar, MF_POPUP, (UINT_PTR)e, L"&Edición");
  HMENU f = CreatePopupMenu();
  AppendMenuW(f, MF_STRING, MI_FX_ITEM, L"Efectos del &elemento...\tCtrl+E");
  AppendMenuW(f, MF_STRING, MI_FX_TRACK, L"Efectos de la &pista...\tCtrl+Mayús+E");
  AppendMenuW(bar, MF_POPUP, (UINT_PTR)f, L"E&fectos");
  HMENU c2 = CreatePopupMenu();
  AppendMenuW(c2, MF_STRING, MI_PLAY, L"&Reproducir o pausar\tEspacio");
  AppendMenuW(c2, MF_STRING, MI_REC, L"&Grabar o parar\tR");
  AppendMenuW(c2, MF_STRING, MI_HOME, L"Ir al &principio\tInicio");
  AppendMenuW(c2, MF_STRING, MI_END, L"Ir al &final\tFin");
  AppendMenuW(c2, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(c2, MF_STRING, MI_ARM, L"&Activar o desactivar pista\tIntro");
  AppendMenuW(c2, MF_STRING, MI_MUTE, L"&Silenciar pista\tM");
  AppendMenuW(c2, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(c2, MF_STRING, MI_PREV_ITEM, L"Elemento an&terior\tCtrl+Izquierda o Alt+Izquierda");
  AppendMenuW(c2, MF_STRING, MI_NEXT_ITEM, L"Elemento &siguiente\tCtrl+Derecha o Alt+Derecha");
  AppendMenuW(c2, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(c2, MF_STRING, MI_TEST1, L"Prueba de anuncio &1 (foco y cambio de nombre)");
  AppendMenuW(c2, MF_STRING, MI_TEST2, L"Prueba de anuncio &2 (región activa)");
  AppendMenuW(c2, MF_STRING, MI_TEST3, L"Prueba de anuncio &3 (notificación UIA)");
  AppendMenuW(c2, MF_STRING, MI_TEST4, L"Prueba de anuncio &4 (rebote de foco)");
  AppendMenuW(c2, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(c2, MF_STRING, MI_UPDATE, L"Buscar &actualizaciones\tCtrl+U");
  AppendMenuW(c2, MF_STRING, MI_VERSION, L"&Versión del programa");
  AppendMenuW(bar, MF_POPUP, (UINT_PTR)c2, L"&Controles");
  return bar;
}
static void menu_action(int id) {
  switch (id) {
    case MI_IMPORT: import_dialog(); break;
    case MI_EXIT: PostQuitMessage(0); break;
    case MI_COPY: handle_action('C', true, false); break;
    case MI_CUT: handle_action('X', true, false); break;
    case MI_PASTE: handle_action('V', true, false); break;
    case MI_DELETE: handle_action(VK_DELETE, false, false); break;
    case MI_UNDO: handle_action('Z', true, false); break;
    case MI_REDO: handle_action('Y', true, false); break;
    case MI_PROCESS: handle_action('D', true, false); break;
    case MI_FX_ITEM: handle_action('E', true, false); break;
    case MI_FX_TRACK: handle_action('E', true, true); break;
    case MI_PLAY: handle_action(VK_SPACE, false, false); break;
    case MI_REC: handle_action('R', false, false); break;
    case MI_HOME: handle_action(VK_HOME, false, false); break;
    case MI_END: handle_action(VK_END, false, false); break;
    case MI_ARM: handle_action(VK_RETURN, false, false); break;
    case MI_MUTE: handle_action('M', false, false); break;
    case MI_PREV_ITEM: handle_action(VK_LEFT, false, false); break;
    case MI_NEXT_ITEM: handle_action(VK_RIGHT, false, false); break;
    case MI_UPDATE: handle_action('U', true, false); break;
    case MI_VERSION: say(std::string("Versión ") + sre::build_id()); break;
    case MI_TEST1: case MI_TEST2: case MI_TEST3: case MI_TEST4:
      g_test_mech = (int)id - MI_TEST1 + 1; fire_test(g_test_mech, false); SetTimer(g_hwnd, T_TEST_SECOND, 900, nullptr); break;
  }
}
static WNDPROC g_oldlb;
static LRESULT CALLBACK LbProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_KEYDOWN) { if (w == VK_LEFT || w == VK_RIGHT) diag(std::string("tecla KEYDOWN ") + (w == VK_RIGHT ? "derecha" : "izquierda") + " ctrl=" + ((GetKeyState(VK_CONTROL) & 0x8000) ? "1" : "0") + " foco-en-lista=" + (GetFocus() == g_lt ? "1" : "0") + " sel=" + std::to_string((int)SendMessageW(g_lt, LB_GETCURSEL, 0, 0))); handle_action((int)w, !!(GetKeyState(VK_CONTROL) & 0x8000), !!(GetKeyState(VK_SHIFT) & 0x8000)); return 0; }
  // Alt+Left/Right: same item move, arrives as SYSKEY and does not clash with NVDA's word navigation.
  if (m == WM_SYSKEYDOWN && (w == VK_LEFT || w == VK_RIGHT)) { diag(std::string("tecla SYSKEYDOWN ") + (w == VK_RIGHT ? "derecha" : "izquierda") + " (alt) foco-en-lista=" + (GetFocus() == g_lt ? "1" : "0")); handle_action((int)w, false, false); return 0; }
  if (m == WM_CHAR) return 0;
  if (m == WM_GETDLGCODE) return DLGC_WANTALLKEYS;
  return CallWindowProcW(g_oldlb, h, m, w, l);
}
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  switch (m) {
    case WM_SIZE: { int W_ = LOWORD(l), H_ = HIWORD(l);
      MoveWindow(g_lbl1, 8, 4, W_ - 16, 20, TRUE); MoveWindow(g_lt, 8, 26, W_ - 16, H_ - 34, TRUE); return 0; }
    case WM_SETFOCUS: SetFocus(g_lt); return 0;
    case WM_TIMER:
      if (w == T_TEST_SECOND) { KillTimer(h, T_TEST_SECOND); if (g_test_mech) { fire_test(g_test_mech, true); g_test_mech = 0; } return 0; }
      if (w == T_FOCUS_BACK) { KillTimer(h, T_FOCUS_BACK); SetFocus(g_lt); return 0; }
      if (g_rec) { std::vector<float> a, b; g_io.drain_capture(a, b); g_rl.insert(g_rl.end(), a.begin(), a.end()); g_rr.insert(g_rr.end(), b.begin(), b.end()); } return 0;
    case sre::WM_UPD_ANNOUNCE: { std::string* s = (std::string*)l; diag("anuncio updater: " + *s); say(*s); delete s; return 0; }
    case sre::WM_UPD_QUIT: PostQuitMessage(0); return 0;
    case WM_COMMAND:
      if (HIWORD(w) == LBN_SELCHANGE && (HWND)l == g_lt) { int s = (int)SendMessageW(g_lt, LB_GETCURSEL, 0, 0); if (s >= 0) g_m.edit([&](Project& p) { p.cur_track = s; }); }
      else if (HIWORD(w) == 0 && l == 0) menu_action(LOWORD(w));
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
  SetMenu(g_hwnd, make_menus());
  g_lbl1 = CreateWindowW(L"STATIC", L"Pistas", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, g_hwnd, 0, hi, 0);
  g_sp = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_READONLY | ES_MULTILINE, -400, -400, 200, 24, g_hwnd, 0, hi, 0);
  g_lt = CreateWindowW(L"LISTBOX", L"Pistas", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0, 0, 10, 10, g_hwnd, (HMENU)101, hi, 0);
  g_oldlb = (WNDPROC)SetWindowLongPtrW(g_lt, GWLP_WNDPROC, (LONG_PTR)LbProc);
  { INITCOMMONCONTROLSEX ic{sizeof ic, ICC_BAR_CLASSES}; InitCommonControlsEx(&ic); }
  fill_all(); g_io.start_playback(g_eng);
  if (GetEnvironmentVariableW(L"SRE_NO_UPDATE_CHECK", nullptr, 0) == 0) sre::updater_check_async(g_hwnd, false);  // tests set this so the announcement cannot race their keystrokes
  diag(std::string("inicio del programa, version ") + sre::build_id());
  ShowWindow(g_hwnd, show); SetFocus(g_lt);
  MSG msg; while (GetMessage(&msg, 0, 0, 0)) { if (!IsDialogMessageW(g_hwnd, &msg)) { TranslateMessage(&msg); DispatchMessage(&msg); } }
  return 0;
}
