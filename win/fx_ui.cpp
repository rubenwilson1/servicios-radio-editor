// Effect-chain dialog implementation (classes live in fx_ui_internal.h).
#include "fx_ui_internal.h"
using namespace tk;
namespace sre {

void ChainDialog::refill(int sel) {
  auto fx = m.read([&](const Project& p) { return item >= 0 ? p.tracks[track].items[item].fx : p.tracks[track].fx; });
  SendMessageW(list, LB_RESETCONTENT, 0, 0);
  if (fx.empty()) SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)L"Sin efectos");
  else for (size_t i = 0; i < fx.size(); ++i) {
    std::string s = std::to_string(i + 1) + ". " + fx_type_name(fx[i].type) + (fx[i].enabled ? ", activado" : ", desactivado");
    SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)W2(s).c_str());
  }
  if (!fx.empty()) SendMessageW(list, LB_SETCURSEL, std::min<int>(sel, (int)fx.size() - 1), 0);
}
void ChainDialog::build() {
  add(L"STATIC", L"Cadena de efectos", 0, 10, 8, 460, 18, 0);
  list = add(L"LISTBOX", L"", LBS_NOTIFY | WS_VSCROLL, 10, 30, 460, 180, ID_LIST);
  add(L"BUTTON", L"&Añadir efecto", 0, 10, 222, 108, 28, ID_ADD);
  add(L"BUTTON", L"&Quitar", 0, 126, 222, 80, 28, ID_DEL);
  add(L"BUTTON", L"Act&ivar/Desactivar", 0, 214, 222, 140, 28, ID_TOGGLE);
  add(L"BUTTON", L"&Parámetros", 0, 362, 222, 108, 28, ID_PARAMS);
  add(L"BUTTON", L"&Cerrar", 0, 390, 258, 80, 28, ID_CLOSE);
  refill(0); SetFocus(list);
}
void ChainDialog::on_command(int id, HWND) {
  int s = sel();
  if (id == ID_CLOSE) { done = true; return; }
  if (id == ID_ADD) { add_dialog(); return; }
  if (s < 0 || s >= count()) return;
  if (id == ID_DEL) { m.edit([&](Project& p) { chain(p).erase(chain(p).begin() + s); }); refill(s); }
  else if (id == ID_TOGGLE) { m.edit([&](Project& p) { chain(p)[s].enabled = !chain(p)[s].enabled; }); refill(s); }
  else if (id == ID_PARAMS) { params_dialog(s); }
}
void ChainDialog::on_key(HWND ctl, int vkey, bool) {
  if (ctl != list) return;
  int s = sel();
  if (s < 0 || s >= count()) return;
  if (vkey == VK_RETURN) params_dialog(s);
  else if (vkey == VK_DELETE) { m.edit([&](Project& p) { chain(p).erase(chain(p).begin() + s); }); refill(s); }
  else if (vkey == VK_SPACE) { m.edit([&](Project& p) { chain(p)[s].enabled = !chain(p)[s].enabled; }); refill(s); }
}
// List of effect types; Enter adds the selected type with default values.
struct AddDialog : Modal {
  SharedModel& m; ChainDialog& parent; HWND list = 0;
  AddDialog(SharedModel& m_, ChainDialog& p) : m(m_), parent(p) {}
  void build() override {
    add(L"STATIC", L"Elige un efecto", 0, 10, 8, 320, 18, 0);
    list = add(L"LISTBOX", L"", LBS_NOTIFY, 10, 30, 320, 220, 100);
    for (int i = 0; i < fx_type_count(); ++i) SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)W2(fx_type_name(i)).c_str());
    SendMessageW(list, LB_SETCURSEL, 0, 0); SetFocus(list);
  }
  void choose() {
    int s = (int)SendMessageW(list, LB_GETCURSEL, 0, 0); if (s < 0) return;
    m.edit([&](Project& p) { parent.chain(p).push_back(fx_default_slot(s)); });
    done = true;
  }
  void on_key(HWND ctl, int vkey, bool) override { if (ctl == list && vkey == VK_RETURN) choose(); }
};
void ChainDialog::add_dialog() {
  AddDialog d(m, *this); d.run(hwnd, L"Añadir efecto", 350, 300);
  refill(count() - 1); SetFocus(list);
}
void fx_chain_dialog(HWND parent, SharedModel& m, int track, int item) {
  ChainDialog d(m, track, item); d.run(parent, W2(d.title()), 490, 300);
}
}
