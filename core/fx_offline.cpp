// Offline (destructive) processes: normalize, silence trim detection, speed change, pitch change.
// Run on the UI thread; the editor swaps the item's source afterwards. Own DSP, no libraries.
#include "fx.h"
#include <algorithm>
#include <cmath>
namespace tk {
static float db2g3(float db) { return std::pow(10.f, db / 20.f); }

std::shared_ptr<Source> fx_normalize(const Source& s, float target_db) {
  float peak = 0;
  for (size_t i = 0; i < s.frames(); ++i) peak = std::max(peak, std::max(std::fabs(s.l[i]), std::fabs(s.r[i])));
  if (peak < 1e-9f) return nullptr;
  float g = db2g3(target_db) / peak;
  auto out = std::make_shared<Source>(); out->l.resize(s.frames()); out->r.resize(s.frames());
  for (size_t i = 0; i < s.frames(); ++i) { out->l[i] = s.l[i] * g; out->r[i] = s.r[i] * g; }
  return out;
}
bool fx_find_silence_trim(const Source& s, float threshold_db, size_t* first, size_t* last) {
  float th = db2g3(threshold_db); size_t n = s.frames(), a = 0, b = n;
  while (a < n && std::max(std::fabs(s.l[a]), std::fabs(s.r[a])) <= th) ++a;
  while (b > a && std::max(std::fabs(s.l[b - 1]), std::fabs(s.r[b - 1])) <= th) --b;
  if (a == 0 && b == n) return false;  // nothing to trim
  if (a >= b) { a = 0; b = 0; }        // all silence: caller decides
  *first = a; *last = b; return true;
}
std::shared_ptr<Source> fx_change_speed(const Source& s, double factor) {
  if (factor <= 0.05) return nullptr;
  size_t n = s.frames(), out_n = (size_t)std::max(1.0, std::floor(n / factor));
  auto out = std::make_shared<Source>(); out->l.resize(out_n); out->r.resize(out_n);
  for (size_t i = 0; i < out_n; ++i) {
    double sp = i * factor; size_t i0 = std::min((size_t)sp, n - 1), i1 = std::min(i0 + 1, n - 1);
    float f = (float)(sp - std::floor(sp));
    out->l[i] = s.l[i0] + (s.l[i1] - s.l[i0]) * f;
    out->r[i] = s.r[i0] + (s.r[i1] - s.r[i0]) * f;
  }
  return out;
}
// Pitch shift preserving length: resample by f, then WSOLA back to the original length.
std::shared_ptr<Source> fx_change_pitch(const Source& s, double semitones) {
  double f = std::pow(2.0, semitones / 12.0);
  auto sp = fx_change_speed(s, f);  // length n/f
  if (!sp) return nullptr;
  const Source& x = *sp;
  size_t xn = x.frames(), out_n = s.frames();
  auto out = std::make_shared<Source>(); out->l.assign(out_n, 0); out->r.assign(out_n, 0);
  const int win = 2048, hop = 512, search = 256;  // frames at 48 kHz
  double in_pos = 0; double step = ((double)xn - win) / std::max<size_t>(1, (out_n - win) / hop);
  std::vector<float> ola(out_n + win, 0);  // overlap-add normalization (Hann sum)
  for (size_t op = 0; op + win <= out_n; op += hop, in_pos += step) {
    int ip = (int)in_pos;
    // WSOLA: search the best-matching position near ip using the previous output tail
    int best = ip;
    if (op > 0) {
      float best_c = -1e30f;
      int lo = std::max(0, ip - search), hi = std::min((int)xn - win, ip + search);
      for (int cand = lo; cand <= hi; cand += 8) {
        float c = 0; for (int k = 0; k < 128; k += 4) c += out->l[op + k - hop > 0 ? op - hop + k : k] * x.l[cand + k];
        if (c > best_c) { best_c = c; best = cand; }
      }
    }
    for (int k = 0; k < win; ++k) {
      float w = 0.5f - 0.5f * std::cos(2 * (float)kPi * k / (win - 1));  // Hann
      size_t si = std::min((size_t)best + k, xn - 1);
      out->l[op + k] += x.l[si] * w; out->r[op + k] += x.r[si] * w; ola[op + k] += w;
    }
  }
  for (size_t i = 0; i < out_n; ++i) { float g = ola[i] > 1e-6f ? 1.f / ola[i] : 1.f; out->l[i] *= g; out->r[i] *= g; }
  return out;
}
}
