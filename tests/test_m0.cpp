#include "../core/a11y_tree.h"
#include "../core/param_dialog.h"
#include <cstdio>
#include <cstdlib>
using namespace tk;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
static Project sample() {
  Project p;
  p.tracks = {{"Voz", false, false, {{"Intro", 0, 12.5, false}, {"Entrevista", 15, 125.5, true}}}, {"Música", true, false, {{"Cortinilla", 2, 8, false}}}};
  return p;
}
int main() {
  Project p = sample(); View v;
  AccNode r = build_tree(p, v, 1000);
  CHECK(r.name == "Línea de tiempo"); CHECK(r.children.size() == 2);
  CHECK(r.children[0].name == "Pista 1: Voz"); CHECK(r.children[1].value == "1 ítem, silenciada");
  CHECK(r.children[0].children[1].value == "inicio 15,0 s, duración 2 min 05,5 s");
  // Sync: tree rects equal painter geometry (same functions)
  Rect pr = item_rect(v, 0, p.tracks[0].items[1]);
  Rect ar = r.children[0].children[1].rect;
  CHECK(pr.x == ar.x && pr.y == ar.y && pr.w == ar.w && pr.h == ar.h);
  // Item rect lies inside its track rect
  Rect tr = r.children[0].rect; CHECK(ar.y >= tr.y && ar.y + ar.h <= tr.y + tr.h);
  // Exactly one focused node, follows keyboard model
  auto count_focus = [&](const AccNode& root) { int c = 0; for (auto& t : root.children) { c += t.focused; for (auto& i : t.children) c += i.focused; } return c; };
  CHECK(count_focus(r) == 1 && r.children[0].focused);
  CHECK(nav_next_item(p)); CHECK(announce_focus(p) == "Intro, ítem 1 de 2, inicio 0,0 s, duración 12,5 s");
  CHECK(count_focus(build_tree(p, v, 1000)) == 1 && build_tree(p, v, 1000).children[0].children[0].focused);
  CHECK(nav_next_item(p)); CHECK(!nav_next_item(p));
  CHECK(nav_next_track(p) && p.cur_item == -1); CHECK(announce_focus(p) == "Pista 2: Música, 1 ítem");
  CHECK(!nav_next_track(p)); CHECK(nav_prev_track(p));
  // Param dialog
  MockPlugin mp; ParamDialog d{&mp};
  CHECK(d.announce() == "Ganancia, -24.0 dB, 1 de 5");
  CHECK(d.adjust(+1, false) == "-22.6 dB"); CHECK(d.adjust(-1, true) != "");
  d.next(); CHECK(d.announce() == "Umbral, 25 %, 2 de 5");
  CHECK(d.find_prefix("b", d.cur) == 4); CHECK(d.find_prefix("zz", 0) == -1);
  d.last(); CHECK(d.adjust(+1, false) == "activado"); CHECK(d.adjust(-1, false) == "desactivado");
  CHECK(d.jump(true) == "activado");
  CHECK(fmt_time(59.96) == "60,0 s" || fmt_time(59.96) == "1 min 00,0 s");
  std::printf(fails ? "FAILED %d\n" : "ALL OK\n", fails);
  return fails ? 1 : 0;
}
