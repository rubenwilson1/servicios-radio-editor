#include "../core/audio.h"
#include <cmath>
#include <cstdio>
#include <thread>
using namespace tk;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
static std::shared_ptr<Source> dc(float v, double sec) { auto s = std::make_shared<Source>(); size_t n = (size_t)(sec * kRate); s->l.assign(n, v); s->r.assign(n, v); return s; }
int main() {
  SharedModel m; int a = m.add_source(dc(0.5f, 10)), b = m.add_source(dc(0.25f, 10));
  m.edit([&](Project& p) {
    p.tracks.resize(2); p.tracks[0].name = "A"; p.tracks[1].name = "B";
    Item i1; i1.name = "x"; i1.start = 1; i1.length = 2; i1.source = a; i1.fade_in = 1; i1.fade_out = 1;
    Item i2; i2.name = "y"; i2.start = 2; i2.length = 2; i2.source = b;
    p.tracks[0].items.push_back(i1); p.tracks[1].items.push_back(i2); });
  auto s = m.snapshot(); std::vector<float> R; auto L = render_all(*s, &R);
  CHECK((int)L.size() == 4 * kRate);
  CHECK(std::fabs(L[0]) < 1e-6);                          // silence before first item
  CHECK(std::fabs(L[kRate] - 0.f) < 1e-3);                // fade-in starts at 0
  CHECK(std::fabs(L[(int)(1.5 * kRate)] - 0.25f) < 1e-3); // mid fade-in: 0.5*0.5
  CHECK(std::fabs(L[(int)(2.0 * kRate)] - 0.75f) < 2e-3);   // x at full (0.5) + y (0.25)
  CHECK(std::fabs(L[(int)(2.5 * kRate)] - 0.5f) < 2e-3);   // x fading out (0.25) + y (0.25)
  CHECK(std::fabs(L[(int)(3.5 * kRate)] - 0.25f) < 2e-3);   // only y
  CHECK(L == R);
  // Block-split independence
  std::vector<float> R2; auto L2 = render_all(*s, &R2, 77); CHECK(L2 == L);
  auto L3 = render_all(*s, &R2, 4096); CHECK(L3 == L);
  // Mute / solo
  m.edit([](Project& p) { p.tracks[0].mute = true; });
  auto L4 = render_all(*m.snapshot(), nullptr); CHECK(std::fabs(L4[(int)(2.5 * kRate)] - 0.25f) < 1e-4 && std::fabs(L4[(int)(1.5 * kRate)]) < 1e-6);
  m.edit([](Project& p) { p.tracks[0].mute = false; p.tracks[1].solo = true; });
  auto L5 = render_all(*m.snapshot(), nullptr); CHECK(std::fabs(L5[(int)(1.5 * kRate)]) < 1e-6);
  m.edit([](Project& p) { p.tracks[1].solo = false; p.tracks[1].gain = 0.5f; });
  CHECK(std::fabs(render_all(*m.snapshot(), nullptr)[(int)(3.9 * kRate)] - 0.125f) < 1e-3);
  // Source offset
  { SharedModel q; auto src = std::make_shared<Source>(); src->l.resize(kRate); src->r.resize(kRate); for (int i = 0; i < kRate; ++i) src->l[i] = src->r[i] = i / (float)kRate;
    int id = q.add_source(src); q.edit([&](Project& p) { p.tracks.resize(1); Item it; it.source = id; it.start = 0; it.length = 0.5; it.src_offset = 0.25; p.tracks[0].items.push_back(it); });
    auto o = render_all(*q.snapshot(), nullptr); CHECK(std::fabs(o[0] - 0.25f) < 1e-4); CHECK((int)o.size() == kRate / 2); }
  // WAV round trip + read PCM16
  write_wav("rt.wav", L, R); Source back; std::string err; CHECK(read_wav("rt.wav", back, &err)); CHECK(back.l == L);
  CHECK(!read_wav("does-not-exist.wav", back, &err) && !err.empty());
  // Engine transport
  { Engine e(m); std::vector<float> l(256), r(256); e.process(l.data(), r.data(), 256); CHECK(e.position() == 0); e.seek(3 * kRate); e.play();
    e.process(l.data(), r.data(), 256); CHECK(e.position() == 3 * kRate + 256); e.pause(); e.process(l.data(), r.data(), 256); CHECK(l[0] == 0.f && e.position() == 3 * kRate + 256); }
  // Concurrency: UI-side edits + UIA-side reads + audio-side snapshots
  { std::atomic<bool> stop{false}; Engine e(m); e.play();
    std::thread audio([&] { std::vector<float> l(128), r(128); while (!stop) e.process(l.data(), r.data(), 128); });
    std::thread uia([&] { while (!stop) m.read([](const Project& p) { return p.tracks.size() + (p.tracks.empty() ? 0 : p.tracks[0].items.size()); }); });
    for (int i = 0; i < 2000; ++i) m.edit([&](Project& p) { p.tracks[0].gain = (i % 2) ? 1.f : 0.5f; if (i % 100 == 0) { Item it; it.source = 0; it.length = 0.1; p.tracks[0].items.push_back(it); } });
    stop = true; audio.join(); uia.join(); CHECK(true); }
  std::printf(fails ? "FAILED %d\n" : "ALL OK\n", fails); return fails ? 1 : 0;
}
