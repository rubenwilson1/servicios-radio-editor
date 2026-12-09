#include "audio.h"
#include "fx.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
namespace tk {
SharedModel::SharedModel() { publish(); }
int SharedModel::add_source(std::shared_ptr<const Source> s) { std::lock_guard<std::mutex> g(m_); sources_.push_back(std::move(s)); publish(); return (int)sources_.size() - 1; }
void SharedModel::publish() { auto s = std::make_shared<Snapshot>(); s->project = proj_; s->sources = sources_; std::atomic_store(&snap_, std::shared_ptr<const Snapshot>(s)); }

static float fade_gain(const Item& it, double t) {  // t = seconds from item start
  float g = it.gain;
  if (it.fade_in > 0 && t < it.fade_in) g *= (float)(t / it.fade_in);
  double rem = it.length - t;
  if (it.fade_out > 0 && rem < it.fade_out) g *= (float)(rem / it.fade_out);
  return g < 0 ? 0 : g;
}
void mix_block(const Snapshot& s, int64_t pos, int n, float* L, float* R, FxPool* pool) {
  std::fill(L, L + n, 0.f); std::fill(R, R + n, 0.f);
  bool any_solo = false; for (auto& t : s.project.tracks) any_solo |= t.solo;
  float *tl = nullptr, *tr2 = nullptr, *il = nullptr, *ir = nullptr;
  for (int ti = 0; ti < (int)s.project.tracks.size(); ++ti) {
    const Track& tr = s.project.tracks[ti];
    if (tr.mute || (any_solo && !tr.solo)) continue;
    bool track_fx = pool && !tr.fx.empty();
    float* dl = L; float* dr = R;
    if (track_fx) { if (!tl) pool->scratch(n, &tl, &tr2, &il, &ir); std::fill(tl, tl + n, 0.f); std::fill(tr2, tr2 + n, 0.f); dl = tl; dr = tr2; }
    for (int ii = 0; ii < (int)tr.items.size(); ++ii) {
      const Item& it = tr.items[ii];
      if (it.source < 0 || it.source >= (int)s.sources.size()) continue;
      const Source& src = *s.sources[it.source];
      int64_t a = (int64_t)std::llround(it.start * kRate), len = (int64_t)std::llround(it.length * kRate);
      int64_t so = (int64_t)std::llround(it.src_offset * kRate);
      int64_t lo = std::max<int64_t>(pos, a), hi = std::min<int64_t>(pos + n, a + len);
      if (lo >= hi) continue;
      float* wl = dl + (lo - pos); float* wr = dr + (lo - pos);  // where this item lands in the block
      if (pool && !it.fx.empty()) {  // render into scratch, run the item chain, then add
        if (!tl) pool->scratch(n, &tl, &tr2, &il, &ir);
        std::fill(il, il + (hi - lo), 0.f); std::fill(ir, ir + (hi - lo), 0.f);
        for (int64_t f = lo; f < hi; ++f) {
          int64_t si = so + (f - a); if (si < 0 || si >= (int64_t)src.frames()) continue;
          float g = fade_gain(it, (double)(f - a) / kRate);
          il[f - lo] += src.l[si] * g; ir[f - lo] += src.r[si] * g;
        }
        pool->chain(ti, ii).process(il, ir, (int)(hi - lo), it.fx);
        for (int64_t f = lo; f < hi; ++f) { wl[f - lo] += il[f - lo] * tr.gain; wr[f - lo] += ir[f - lo] * tr.gain; }
      } else {
        for (int64_t f = lo; f < hi; ++f) {
          int64_t si = so + (f - a); if (si < 0 || si >= (int64_t)src.frames()) continue;
          float g = fade_gain(it, (double)(f - a) / kRate) * tr.gain;
          wl[f - lo] += src.l[si] * g; wr[f - lo] += src.r[si] * g;
        }
      }
    }
    if (track_fx) {  // run the track chain on the summed track buffer, then add to the mix
      pool->chain(ti, -1).process(dl, dr, n, tr.fx);
      for (int i = 0; i < n; ++i) { L[i] += dl[i]; R[i] += dr[i]; }
    }
  }
}
Engine::Engine(SharedModel& m) : m_(m) {}
Engine::~Engine() = default;
void Engine::process(float* l, float* r, int n) {
  if (!playing_) { std::memset(l, 0, n * sizeof(float)); std::memset(r, 0, n * sizeof(float)); return; }
  if (!pool_) pool_ = std::make_unique<FxPool>();
  auto snap = m_.snapshot(); int64_t p = pos_;
  mix_block(*snap, p, n, l, r, pool_.get()); pool_->sweep(snap->project); pos_ = p + n;
}
double project_length(const Project& p) { double e = 0; for (auto& t : p.tracks) for (auto& i : t.items) e = std::max(e, i.start + i.length); return e; }
std::vector<float> render_all(const Snapshot& s, std::vector<float>* right, int block) {
  int64_t total = (int64_t)std::ceil(project_length(s.project) * kRate);
  std::vector<float> L(total), R(total); FxPool pool;
  for (int64_t p = 0; p < total; p += block) { int n = (int)std::min<int64_t>(block, total - p); mix_block(s, p, n, &L[p], &R[p], &pool); }
  if (right) *right = std::move(R);
  return L;
}
// ---- WAV ----
static uint32_t rd32(const unsigned char* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16(const unsigned char* p) { return p[0] | p[1] << 8; }
bool read_wav(const std::string& path, Source& out, std::string* err) {
  auto fail = [&](const char* m) { if (err) *err = m; return false; };
  FILE* f = std::fopen(path.c_str(), "rb"); if (!f) return fail("no se puede abrir el archivo");
  std::vector<unsigned char> d; unsigned char buf[65536]; size_t k; while ((k = std::fread(buf, 1, sizeof buf, f)) > 0) d.insert(d.end(), buf, buf + k); std::fclose(f);
  if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) || std::memcmp(d.data() + 8, "WAVE", 4)) return fail("no es un WAV");
  int fmt = 0, ch = 0, bits = 0; uint32_t rate = 0; const unsigned char* data = nullptr; size_t dlen = 0;
  for (size_t p = 12; p + 8 <= d.size();) {
    uint32_t sz = rd32(&d[p + 4]); const unsigned char* c = &d[p + 8];
    if (!std::memcmp(&d[p], "fmt ", 4) && p + 8 + 16 <= d.size()) { fmt = rd16(c); ch = rd16(c + 2); rate = rd32(c + 4); bits = rd16(c + 14); if (fmt == 0xFFFE && sz >= 26) fmt = rd16(c + 24); }
    else if (!std::memcmp(&d[p], "data", 4)) { data = c; dlen = std::min<size_t>(sz, d.size() - p - 8); }
    p += 8 + sz + (sz & 1);
  }
  if (!data) return fail("WAV sin datos");
  if (rate != kRate) return fail("frecuencia no soportada (se necesita 48000 Hz por ahora)");
  if (ch < 1 || ch > 2) return fail("solo mono o estéreo");
  bool isf = fmt == 3 && bits == 32; if (!(fmt == 1 && (bits == 16 || bits == 24 || bits == 32)) && !isf) return fail("formato de muestra no soportado");
  int bps = bits / 8; size_t frames = dlen / (bps * ch); out.l.resize(frames); out.r.resize(frames);
  for (size_t i = 0; i < frames; ++i) for (int c = 0; c < ch; ++c) {
    const unsigned char* q = data + (i * ch + c) * bps; float v;
    if (isf) { uint32_t u = rd32(q); std::memcpy(&v, &u, 4); }
    else if (bits == 16) v = (int16_t)rd16(q) / 32768.f;
    else if (bits == 24) v = ((int32_t)(q[0] << 8 | q[1] << 16 | (uint32_t)q[2] << 24) >> 8) / 8388608.f;
    else v = (int32_t)rd32(q) / 2147483648.f;
    (c ? out.r : out.l)[i] = v; if (ch == 1) out.r[i] = v;
  }
  return true;
}
bool write_wav(const std::string& path, const std::vector<float>& L, const std::vector<float>& R) {
  FILE* f = std::fopen(path.c_str(), "wb"); if (!f) return false;
  uint32_t n = (uint32_t)L.size(), dl = n * 8; auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); }; auto w16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
  std::fwrite("RIFF", 1, 4, f); w32(36 + dl); std::fwrite("WAVEfmt ", 1, 8, f); w32(16); w16(3); w16(2); w32(kRate); w32(kRate * 8); w16(8); w16(32);
  std::fwrite("data", 1, 4, f); w32(dl);
  for (uint32_t i = 0; i < n; ++i) { float a[2] = {L[i], R[i]}; std::fwrite(a, 4, 2, f); }
  return std::fclose(f) == 0;
}
}
