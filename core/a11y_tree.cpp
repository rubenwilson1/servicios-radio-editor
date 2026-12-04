#include "a11y_tree.h"
#include <cstdio>
namespace tk {
std::string fmt_time(double s) {
  int m = (int)(s / 60); double r = s - m * 60; char b[64];
  int whole = (int)r; int dec = (int)((r - whole) * 10 + 0.5); if (dec == 10) { whole++; dec = 0; }
  if (m > 0) std::snprintf(b, sizeof b, "%d min %02d,%d s", m, whole, dec);
  else std::snprintf(b, sizeof b, "%d,%d s", whole, dec);
  return b;
}
static std::string item_value(const Item& it) { return "inicio " + fmt_time(it.start) + ", duración " + fmt_time(it.length); }
AccNode build_tree(const Project& p, const View& v, int width) {
  AccNode root{Role::Timeline, "Línea de tiempo", "", {0, 0, width, (int)p.tracks.size() * v.track_h}};
  for (int t = 0; t < (int)p.tracks.size(); ++t) {
    const Track& tr = p.tracks[t];
    std::string st; if (tr.mute) st += ", silenciada"; if (tr.solo) st += ", solo";
    AccNode tn{Role::Track, "Pista " + std::to_string(t + 1) + ": " + tr.name, std::to_string(tr.items.size()) + (tr.items.size() == 1 ? " ítem" : " ítems") + st, track_rect(v, t, width)};
    tn.focused = (t == p.cur_track && p.cur_item < 0); tn.selected = (t == p.cur_track);
    for (int i = 0; i < (int)tr.items.size(); ++i) {
      const Item& it = tr.items[i];
      AccNode in{Role::Item, it.name, item_value(it), item_rect(v, t, it)};
      in.selected = it.selected; in.focused = (t == p.cur_track && i == p.cur_item);
      tn.children.push_back(in);
    }
    root.children.push_back(tn);
  }
  return root;
}
std::string announce_focus(const Project& p) {
  if (p.tracks.empty()) return "Sin pistas";
  const Track& t = p.tracks[p.cur_track];
  if (p.cur_item < 0) return "Pista " + std::to_string(p.cur_track + 1) + ": " + t.name + ", " + std::to_string(t.items.size()) + (t.items.size() == 1 ? " ítem" : " ítems");
  const Item& it = t.items[p.cur_item];
  return it.name + ", ítem " + std::to_string(p.cur_item + 1) + " de " + std::to_string(t.items.size()) + ", " + item_value(it);
}
bool nav_next_track(Project& p) { if (p.cur_track + 1 >= (int)p.tracks.size()) return false; p.cur_track++; p.cur_item = -1; return true; }
bool nav_prev_track(Project& p) { if (p.cur_track <= 0) return false; p.cur_track--; p.cur_item = -1; return true; }
bool nav_next_item(Project& p) { if (p.tracks.empty() || p.cur_item + 1 >= (int)p.tracks[p.cur_track].items.size()) return false; p.cur_item++; return true; }
bool nav_prev_item(Project& p) { if (p.cur_item < 0) return false; p.cur_item--; return true; }
}
