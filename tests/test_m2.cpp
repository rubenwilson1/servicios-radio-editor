#include "../core/editor.h"
#include <cmath>
#include <cstdio>
using namespace tk;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
static std::vector<float> rnd(const SharedModel& m) { return render_all(*m.snapshot(), nullptr); }
int main() {
  SharedModel m; auto src = std::make_shared<Source>(); size_t n = 10 * kRate; src->l.resize(n); src->r.resize(n);
  for (size_t i = 0; i < n; ++i) src->l[i] = src->r[i] = (float)(i % 1000) / 2000.f + 0.1f;
  int id = m.add_source(src);
  m.edit([&](Project& p) { p.tracks.resize(2); Item it; it.name = "voz"; it.source = id; it.start = 1; it.length = 6; it.src_offset = 2; it.fade_in = 0.5; it.fade_out = 0.5; p.tracks[0].items.push_back(it); });
  auto orig = rnd(m); Editor e(m);
  // Split must not change the audio except where fades were (fade_out stays only on right, fade_in only on left)
  CHECK(!e.split(0, 0, 0.5).size() && !e.split(0, 0, 7.0).size() && !e.split(0, 3, 3.0).size());  // out of range -> nothing
  CHECK(e.split(0, 0, 3.0) == "Dividido en 3,0 s");
  auto s1 = m.snapshot(); const auto& v = s1->project.tracks[0].items;
  CHECK(v.size() == 2 && std::fabs(v[0].length - 2) < 1e-9 && std::fabs(v[1].start - 3) < 1e-9 && std::fabs(v[1].length - 4) < 1e-9 && std::fabs(v[1].src_offset - 4) < 1e-9);
  CHECK(v[0].fade_out == 0 && v[1].fade_in == 0 && v[0].fade_in == 0.5 && v[1].fade_out == 0.5);
  CHECK(rnd(m) == orig);  // seamless split
  // Undo / redo restore exactly
  CHECK(e.undo() == "Deshecho: dividir" && m.snapshot()->project.tracks[0].items.size() == 1 && rnd(m) == orig);
  CHECK(e.redo() == "Rehecho: dividir" && m.snapshot()->project.tracks[0].items.size() == 2);
  // Move
  CHECK(e.move(0, 1, 1.0) == "Movido a 4,0 s"); CHECK(e.move(0, 0, -5.0) == "Movido a 0,0 s");
  CHECK(m.snapshot()->project.tracks[0].items[0].start == 0);
  CHECK(e.move(0, 0, -1.0) == "");  // already at 0: no step recorded
  e.undo(); e.undo(); CHECK(std::fabs(m.snapshot()->project.tracks[0].items[1].start - 3) < 1e-9);
  // Copy / paste to another track, cut, duplicate
  CHECK(e.copy(0, 1) == "Copiado voz"); CHECK(e.paste(1, 20) == "Pegado voz en 20,0 s");
  CHECK(m.snapshot()->project.tracks[1].items.size() == 1 && m.snapshot()->project.tracks[1].items[0].start == 20);
  CHECK(e.paste(9, 0) == "");
  CHECK(e.duplicate(0, 1) == "Duplicado voz"); CHECK(m.snapshot()->project.tracks[0].items.size() == 3 && m.snapshot()->project.tracks[0].items[2].start == 7);
  CHECK(e.cut(0, 2) == "Cortado voz" && m.snapshot()->project.tracks[0].items.size() == 2);
  CHECK(e.set_fades(0, 0, 1, 1) != "" && e.set_fades(0, 0, 5, 5) == "");
  CHECK(e.remove(0, 0) == "Borrado voz"); CHECK(e.remove(0, 7) == "");
  // New edit clears redo
  e.undo(); CHECK(e.can_redo()); e.split(0, 0, 0.5 + 0.0 + 1.0); CHECK(!e.can_redo());
  // Undo everything back to start
  while (e.can_undo()) e.undo(); CHECK(rnd(m) == orig && m.snapshot()->project.tracks[1].items.empty());
  CHECK(e.undo() == "");
  std::printf(fails ? "FAILED %d\n" : "ALL OK\n", fails); return fails ? 1 : 0;
}
