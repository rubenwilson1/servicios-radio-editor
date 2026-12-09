#include "editor.h"
#include "a11y_tree.h"
#include "fx.h"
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
std::string Editor::copy_multi(const std::vector<std::pair<int, int>>& sel) {
  return m_.read([&](const Project& p) -> std::string {
    clip_multi_.clear();
    for (auto& s : sel) if (ok(p, s.first, s.second)) clip_multi_.push_back({s.first, p.tracks[s.first].items[s.second]});
    int n = (int)clip_multi_.size(); if (!n) return "";
    return n == 1 ? "Copiado " + clip_multi_[0].second.name : "Copiados " + std::to_string(n) + " elementos";
  });
}
std::string Editor::remove_multi(const std::vector<std::pair<int, int>>& sel) {
  return apply("borrar", [&](Project& p) -> std::string {
    int n = 0; std::string first;
    for (auto& s : sel) if (ok(p, s.first, s.second)) { const Item& it = p.tracks[s.first].items[s.second];
      if (first.empty()) first = it.name;
      p.tracks[s.first].items.erase(p.tracks[s.first].items.begin() + s.second); ++n; }
    if (!n) return "";
    return n == 1 ? "Borrado " + first : "Borrados " + std::to_string(n) + " elementos";
  });
}
std::string Editor::cut_multi(const std::vector<std::pair<int, int>>& sel) {
  std::string c = copy_multi(sel); if (c.empty()) return "";
  int n = (int)clip_multi_.size(); std::string first = clip_multi_[0].second.name;
  remove_multi(sel);
  return n == 1 ? "Cortado " + first : "Cortados " + std::to_string(n) + " elementos";
}
std::string Editor::paste_multi(double at, const std::vector<bool>& armed) {
  if (clip_multi_.empty()) return "";
  return apply("pegar", [&](Project& p) -> std::string {
    int n = 0;
    for (auto& ci : clip_multi_) {
      int t = ci.first; if (t < 0 || t >= (int)p.tracks.size()) continue;
      if (t < (int)armed.size() && !armed[t]) continue;
      Item it = ci.second; it.start = std::max(0.0, at); it.selected = false;
      auto& v = p.tracks[t].items; auto pos = std::upper_bound(v.begin(), v.end(), it.start, [](double s, const Item& x) { return s < x.start; });
      v.insert(pos, it); ++n; }
    if (!n) return "";
    return n == 1 ? "Pegado en " + fmt_time(std::max(0.0, at)) : "Pegados " + std::to_string(n) + " elementos en " + fmt_time(std::max(0.0, at));
  });
}
std::string Editor::normalize_item(int t, int i, float target_db) {
  auto snap = m_.snapshot(); if (!ok(snap->project, t, i)) return "";
  const Item& it = snap->project.tracks[t].items[i];
  if (it.source < 0 || it.source >= (int)snap->sources.size()) return "";
  auto out = fx_normalize(*snap->sources[it.source], target_db);
  if (!out) return "El elemento está en silencio";
  int id = m_.add_source(out);
  return apply("normalizar", [&](Project& p) -> std::string {
    if (!ok(p, t, i)) return ""; p.tracks[t].items[i].source = id; return "Normalizado " + p.tracks[t].items[i].name; });
}
std::string Editor::trim_silence(int t, int i, float threshold_db) {
  auto snap = m_.snapshot(); if (!ok(snap->project, t, i)) return "";
  const Item& it = snap->project.tracks[t].items[i];
  if (it.source < 0 || it.source >= (int)snap->sources.size()) return "";
  size_t first = 0, last = 0;
  if (!fx_find_silence_trim(*snap->sources[it.source], threshold_db, &first, &last)) return "No hay silencios que truncar";
  return apply("truncar silencios", [&](Project& p) -> std::string {
    if (!ok(p, t, i)) return ""; Item& q = p.tracks[t].items[i];
    q.src_offset += (double)first / kRate;
    double nl = (double)(last - first) / kRate; if (nl <= 0) return "";
    q.length = nl; return "Silencios truncados, duración " + fmt_time(nl); });
}
std::string Editor::change_speed(int t, int i, double factor) {
  auto snap = m_.snapshot(); if (!ok(snap->project, t, i)) return "";
  const Item& it = snap->project.tracks[t].items[i];
  if (it.source < 0 || it.source >= (int)snap->sources.size()) return "";
  auto out = fx_change_speed(*snap->sources[it.source], factor); if (!out) return "";
  int id = m_.add_source(out);
  return apply("cambiar velocidad", [&](Project& p) -> std::string {
    if (!ok(p, t, i)) return ""; Item& q = p.tracks[t].items[i];
    q.source = id; q.src_offset /= factor; q.length /= factor;
    return "Velocidad cambiada, duración " + fmt_time(q.length); });
}
std::string Editor::change_pitch(int t, int i, double semitones) {
  auto snap = m_.snapshot(); if (!ok(snap->project, t, i)) return "";
  const Item& it = snap->project.tracks[t].items[i];
  if (it.source < 0 || it.source >= (int)snap->sources.size()) return "";
  auto out = fx_change_pitch(*snap->sources[it.source], semitones); if (!out) return "";
  int id = m_.add_source(out);
  return apply("cambiar tono", [&](Project& p) -> std::string {
    if (!ok(p, t, i)) return ""; p.tracks[t].items[i].source = id; return "Tono cambiado " + p.tracks[t].items[i].name; });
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
