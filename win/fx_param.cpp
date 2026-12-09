// Parameter dialog for one effect slot + offline-process dialog. Native controls, NVDA-first.
#include "fx_ui_internal.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
using namespace tk;
namespace sre {

// Parameters of one effect slot: search field, parameter list ("nombre, valor unidad"), trackbar.
// Arrows = 1% of the range, PgUp/PgDn = 10%, Home/End = min/max (Rubén's spec).
struct ParamDialog : Modal {
  SharedModel& m; int track, item, slot; int type; int npar;
  HWND edit = 0, list = 0, bar = 0;
  std::vector<int> vis;  // visible param indices after filtering
  enum { ID_EDIT = 200, ID_LIST, ID_BAR, ID_CLOSE };
  ParamDialog(SharedModel& m_, int t, int i, int s) : m(m_), track(t), item(i), slot(s) {
    type = m.read([&](const Project& p) { return slot_chain(p)[s].type; });
    npar = fx_param_count(type);
  }
  const std::vector<FxSlot>& slot_chain(const Project& p) const {
    return item >= 0 ? p.tracks[track].items[item].fx : p.tracks[track].fx;
  }
  std::vector<FxSlot>& slot_chain(Project& p) { return item >= 0 ? p.tracks[track].items[item].fx : p.tracks[track].fx; }
  float getv(int pi) { return m.read([&](const Project& p) { return slot_chain(p)[slot].p[pi]; }); }
  void setv(int pi, float v) { m.edit([&](Project& p) { slot_chain(p)[slot].p[pi] = v; }); }
  std::wstring line(int pi) {
    FxParamDef d = fx_param_def(type, pi);
    return W2(std::string(d.name) + ", " + fx_value_text(type, pi, getv(pi)));
  }
  void refill(int keep) {  // rebuild the list from the search filter, keep selection on param 'keep'
    wchar_t buf[128]; GetWindowTextW(edit, buf, 128);
    std::string q; { int n = WideCharToMultiByte(CP_UTF8, 0, buf, -1, 0, 0, 0, 0); std::string t(n, 0); WideCharToMultiByte(CP_UTF8, 0, buf, -1, &t[0], n, 0, 0); t.resize(n ? n - 1 : 0); q = t; }
    for (auto& c : q) c = (char)std::tolower((unsigned char)c);
    vis.clear(); SendMessageW(list, LB_RESETCONTENT, 0, 0);
    int sel_row = 0;
    for (int i = 0; i < npar; ++i) {
      std::string nm = fx_param_def(type, i).name;
      for (auto& c : nm) c = (char)std::tolower((unsigned char)c);
      if (!q.empty() && nm.find(q) == std::string::npos) continue;
      if (i == keep) sel_row = (int)vis.size();
      vis.push_back(i); SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)line(i).c_str());
    }
    if (!vis.empty()) SendMessageW(list, LB_SETCURSEL, sel_row, 0);
    sync_bar();
  }
  int cur_param() { int r = (int)SendMessageW(list, LB_GETCURSEL, 0, 0); return r >= 0 && r < (int)vis.size() ? vis[r] : -1; }
  void sync_bar() {
    int pi = cur_param(); if (pi < 0) return;
    FxParamDef d = fx_param_def(type, pi);
    float v = getv(pi); int pos = (int)((v - d.mn) / (d.mx - d.mn) * 1000);
    SendMessageW(bar, TBM_SETPOS, TRUE, pos);
  }
  void adjust(int pi, float steps) {  // steps in units of 1% of the range
    FxParamDef d = fx_param_def(type, pi);
    float v = getv(pi) + steps * 0.01f * (d.mx - d.mn);
    v = (std::max)(d.mn, (std::min)(d.mx, v));
    if (d.decimals == 0) v = std::round(v);
    setv(pi, v);
    int row = (int)SendMessageW(list, LB_GETCURSEL, 0, 0);
    SendMessageW(list, LB_DELETESTRING, row, 0); SendMessageW(list, LB_INSERTSTRING, row, (LPARAM)line(pi).c_str());
    SendMessageW(list, LB_SETCURSEL, row, 0);
    NotifyWinEvent(EVENT_OBJECT_FOCUS, list, OBJID_CLIENT, row + 1);  // NVDA re-reads the changed line
    sync_bar();
  }
  void build() override {
    add(L"STATIC", L"Buscar parámetro", 0, 10, 8, 460, 18, 0);
    edit = add(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, 10, 28, 460, 24, ID_EDIT);
    list = add(L"LISTBOX", L"", LBS_NOTIFY | WS_VSCROLL, 10, 58, 460, 160, ID_LIST);
    add(L"STATIC", L"Valor (flechas 1%, Re/Av Pág 10%, Inicio/Fin mínimo y máximo)", 0, 10, 226, 460, 18, 0);
    bar = add(TRACKBAR_CLASSW, L"", TBS_HORZ, 10, 246, 460, 30, ID_BAR);
    SendMessageW(bar, TBM_SETRANGE, TRUE, MAKELONG(0, 1000));
    add(L"BUTTON", L"&Cerrar", 0, 390, 284, 80, 28, ID_CLOSE);
    refill(0); SetFocus(list);
  }
  void on_command(int id, HWND) override {
    if (id == ID_CLOSE) { done = true; return; }
    if (id == ID_LIST) { sync_bar(); }
  }
  void on_edit_change(int id) override { if (id == ID_EDIT) refill(cur_param()); }
  void on_key(HWND ctl, int vkey, bool) override {
    int pi = cur_param();
    if (ctl == list) {
      if (vkey == VK_RETURN || vkey == VK_TAB) { SetFocus(bar); return; }
      if (pi < 0) return;
      if (vkey == VK_LEFT) adjust(pi, -1);
      else if (vkey == VK_RIGHT) adjust(pi, 1);
      else if (vkey == VK_PRIOR) adjust(pi, -10);
      else if (vkey == VK_NEXT) adjust(pi, 10);
      else if (vkey == VK_HOME) { FxParamDef d = fx_param_def(type, pi); setv(pi, d.mn); adjust(pi, 0); }
      else if (vkey == VK_END) { FxParamDef d = fx_param_def(type, pi); setv(pi, d.mx); adjust(pi, 0); }
      return;
    }
    if (ctl == bar) {
      if (pi < 0) return;
      if (vkey == VK_LEFT || vkey == VK_DOWN) adjust(pi, -1);
      else if (vkey == VK_RIGHT || vkey == VK_UP) adjust(pi, 1);
      else if (vkey == VK_PRIOR) adjust(pi, -10);
      else if (vkey == VK_NEXT) adjust(pi, 10);
      else if (vkey == VK_HOME) { FxParamDef d = fx_param_def(type, pi); setv(pi, d.mn); adjust(pi, 0); }
      else if (vkey == VK_END) { FxParamDef d = fx_param_def(type, pi); setv(pi, d.mx); adjust(pi, 0); }
    }
  }
};
void ChainDialog::params_dialog(int slot) {
  int type = m.read([&](const Project& p) { return item >= 0 ? p.tracks[track].items[item].fx[slot].type : p.tracks[track].fx[slot].type; });
  ParamDialog d(m, track, item, slot);
  d.run(hwnd, W2(std::string("Parámetros de ") + fx_type_name(type)), 490, 330);
  refill(slot); SetFocus(list);
}

// ---- Offline processes ----
// One labelled trackbar + value readout + Aceptar/Cancelar.
struct OneParamDialog : Modal {
  std::wstring label, unit; float mn, mx, v; int decimals; bool ok = false;
  HWND bar = 0, val = 0;
  enum { ID_BAR = 300, ID_OK, ID_CANCEL };
  OneParamDialog(std::wstring lbl, std::wstring u, float a, float b, float def, int dec)
    : label(std::move(lbl)), unit(std::move(u)), mn(a), mx(b), v(def), decimals(dec) {}
  void show_v() {
    wchar_t b[128]; _snwprintf(b, 128, L"%s: %.*f %s", label.c_str(), decimals, (double)v, unit.c_str());
    SetWindowTextW(val, b);
  }
  void set_from(float nv) { v = (std::max)(mn, (std::min)(mx, nv)); if (decimals == 0) v = std::round(v); show_v();
    SendMessageW(bar, TBM_SETPOS, TRUE, (int)((v - mn) / (mx - mn) * 1000)); }
  void build() override {
    add(L"STATIC", label + L" (flechas 1%, Re/Av Pág 10%, Inicio/Fin)", 0, 10, 10, 420, 18, 0);
    bar = add(TRACKBAR_CLASSW, L"", TBS_HORZ, 10, 34, 420, 30, ID_BAR);
    SendMessageW(bar, TBM_SETRANGE, TRUE, MAKELONG(0, 1000));
    val = add(L"EDIT", L"", WS_BORDER | ES_READONLY | ES_AUTOHSCROLL, 10, 72, 420, 24, 0);
    add(L"BUTTON", L"&Aceptar", BS_DEFPUSHBUTTON, 250, 110, 86, 28, ID_OK);
    add(L"BUTTON", L"&Cancelar", 0, 344, 110, 86, 28, ID_CANCEL);
    set_from(v); SetFocus(bar);
  }
  void on_command(int id, HWND) override { if (id == ID_OK) { ok = true; done = true; } else if (id == ID_CANCEL) done = true; }
  void on_key(HWND ctl, int vkey, bool) override {
    if (ctl != bar) return;
    float step = 0.01f * (mx - mn);
    if (vkey == VK_LEFT || vkey == VK_DOWN) set_from(v - step);
    else if (vkey == VK_RIGHT || vkey == VK_UP) set_from(v + step);
    else if (vkey == VK_PRIOR) set_from(v - 10 * step);
    else if (vkey == VK_NEXT) set_from(v + 10 * step);
    else if (vkey == VK_HOME) set_from(mn);
    else if (vkey == VK_END) set_from(mx);
  }
};
std::string process_dialog(HWND parent, SharedModel& m, Editor& e, const std::vector<std::pair<int, int>>& sel) {
  if (sel.empty()) return "No hay elementos en las pistas activadas";
  struct ProcDialog : Modal {
    HWND list = 0; int choice = -1;
    void build() override {
      add(L"STATIC", L"Proceso", 0, 10, 8, 320, 18, 0);
      list = add(L"LISTBOX", L"", LBS_NOTIFY, 10, 30, 320, 200, 100);
      const wchar_t* names[4] = {L"Normalizar", L"Truncar silencios", L"Cambiar velocidad", L"Cambiar tono"};
      for (auto n : names) SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)n);
      SendMessageW(list, LB_SETCURSEL, 0, 0); SetFocus(list);
    }
    void on_key(HWND ctl, int vkey, bool) override {
      if (ctl == list && vkey == VK_RETURN) { choice = (int)SendMessageW(list, LB_GETCURSEL, 0, 0); done = true; }
    }
  } d;
  d.run(parent, L"Procesar elemento", 350, 280);
  if (d.choice < 0) return "";
  float v = 0;
  if (d.choice == 0) { OneParamDialog o(L"Nivel máximo", L"dB", -12, 0, -1, 1); o.run(parent, L"Normalizar", 450, 160); if (!o.ok) return ""; v = o.v; }
  else if (d.choice == 1) { OneParamDialog o(L"Umbral", L"dB", -80, -20, -50, 1); o.run(parent, L"Truncar silencios", 450, 160); if (!o.ok) return ""; v = o.v; }
  else if (d.choice == 2) { OneParamDialog o(L"Porcentaje de velocidad", L"%", 50, 200, 100, 0); o.run(parent, L"Cambiar velocidad", 450, 160); if (!o.ok) return ""; v = o.v; }
  else { OneParamDialog o(L"Semitonos", L"", -12, 12, 0, 1); o.run(parent, L"Cambiar tono", 450, 160); if (!o.ok) return ""; v = o.v; }
  int done_n = 0; std::string last;
  for (auto& s : sel) {
    std::string r;
    if (d.choice == 0) r = e.normalize_item(s.first, s.second, v);
    else if (d.choice == 1) r = e.trim_silence(s.first, s.second, v);
    else if (d.choice == 2) r = e.change_speed(s.first, s.second, v / 100.0);
    else r = e.change_pitch(s.first, s.second, v);
    if (!r.empty()) { ++done_n; last = r; }
  }
  if (!done_n) return "No se pudo procesar ningún elemento";
  const char* verb[4] = {"Normalizado", "Silencios truncados", "Velocidad cambiada", "Tono cambiado"};
  return done_n == 1 ? last : std::string(verb[d.choice]) + " en " + std::to_string(done_n) + " elementos";
}
}
