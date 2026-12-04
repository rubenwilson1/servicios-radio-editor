#include "editor.h"
#include "a11y_tree.h"
#include <algorithm>
namespace tk {
template <class F> std::string Editor::apply(const char* label, F&& f) {
  Project before; std::string msg;
  m_.edit([&](Project& p) { before = p; msg = f(p); if (msg.empty()) p = before; });
  if (!msg.empty()) { undo_.push_back({label, std::move(before)}); redo_.clear(); }
  return msg;
}
std::string Editor::split(int t, int i, double at) {
  return apply("dividir", [&](Project& p) -> std::string {
    if (!ok(p, t, i)) return "";
    Item& it = p.tracks[t].items[i]; double eps = 1.0 / kRate;
    if (at <= it.start + eps || at >= it.start + it.length - eps) return "";
    Item r = it; double d = at - it.start;
    r.start = at; r.length = it.length - d; r.src_offset = it.src_offset + d; r.fade_in = 0; r.selected = false;
    it.length = d; it.fade_out = 0;
    p.tracks[t].items.insert(p.tracks[t].items.begin() + i + 1, r);
    return "Dividido en " + fmt_time(at);
  });
}
std::string Editor::remove(int t, int i) {
  return apply("borrar", [&](Project& p) -> std::string {
    if (!ok(p, t, i)) return ""; std::string n = p.tracks[t].items[i].name;
    p.tracks[t].items.erase(p.tracks[t].items.begin() + i);
    int cnt = (int)p.tracks[t].items.size(); if (p.cur_track == t && p.cur_item >= cnt) p.cur_item = cnt - 1;
    return "Borrado " + n; });
}
std::string Editor::copy(int t, int i) {
  return m_.read([&](const Project& p) -> std::string { if (!ok(p, t, i)) return ""; clip_ = p.tracks[t].items[i]; return "Copiado " + clip_->name; });
}
std::string Editor::cut(int t, int i) { std::string c = copy(t, i); if (c.empty()) return ""; remove(t, i); return "Cortado " + clip_->name; }
std::string Editor::paste(int t, double at) {
  if (!clip_) return "";
  return apply("pegar", [&](Project& p) -> std::string {
    if (t < 0 || t >= (int)p.tracks.size()) return "";
    Item it = *clip_; it.start = std::max(0.0, at); it.selected = false;
    auto& v = p.tracks[t].items; auto pos = std::upper_bound(v.begin(), v.end(), it.start, [](double s, const Item& x) { return s < x.start; });
    v.insert(pos, it); return "Pegado " + it.name + " en " + fmt_time(it.start); });
}
std::string Editor::duplicate(int t, int i) {
  return apply("duplicar", [&](Project& p) -> std::string {
    if (!ok(p, t, i)) return ""; Item c = p.tracks[t].items[i]; c.start += c.length; c.selected = false;
    p.tracks[t].items.insert(p.tracks[t].items.begin() + i + 1, c); return "Duplicado " + c.name; });
}
std::string Editor::move(int t, int i, double d) {
  return apply("mover", [&](Project& p) -> std::string {
    if (!ok(p, t, i)) return ""; Item& it = p.tracks[t].items[i]; double ns = std::max(0.0, it.start + d);
    if (ns == it.start) return ""; it.start = ns;
    auto& v = p.tracks[t].items; std::stable_sort(v.begin(), v.end(), [](const Item& a, const Item& b) { return a.start < b.start; });
    return it.name.empty() ? "Movido" : "Movido a " + fmt_time(ns); });
}
std::string Editor::set_fades(int t, int i, double in, double out) {
  return apply("fundidos", [&](Project& p) -> std::string {
    if (!ok(p, t, i) || in < 0 || out < 0) return ""; Item& it = p.tracks[t].items[i];
    if (in + out > it.length) return "";
    it.fade_in = in; it.fade_out = out; return "Fundidos: entrada " + fmt_time(in) + ", salida " + fmt_time(out); });
}
std::string Editor::undo() {
  if (undo_.empty()) return ""; auto s = std::move(undo_.back()); undo_.pop_back(); Project cur;
  m_.edit([&](Project& p) { cur = p; p = s.second; });
  redo_.push_back({s.first, std::move(cur)}); return "Deshecho: " + s.first;
}
std::string Editor::redo() {
  if (redo_.empty()) return ""; auto s = std::move(redo_.back()); redo_.pop_back(); Project cur;
  m_.edit([&](Project& p) { cur = p; p = s.second; });
  undo_.push_back({s.first, std::move(cur)}); return "Rehecho: " + s.first;
}
}
