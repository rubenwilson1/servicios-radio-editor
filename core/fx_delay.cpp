// Delay-family built-in effects: Delay, Chorus, Flanger, Multivoice, Reverb. Own DSP, audio thread only.
#include "fx.h"
#include <algorithm>
#include <cmath>
namespace tk {
// Stereo ring delay with linear-interpolated reads, sized for up to max_ms.
struct StereoDelay {
  std::vector<float> bl, br; size_t w = 0;
  void ensure(int max_frames) { if ((int)bl.size() < max_frames) { bl.assign(max_frames, 0); br.assign(max_frames, 0); w = 0; } }
  void write(float l, float r) { bl[w] = l; br[w] = r; w = (w + 1) % bl.size(); }
  // frames back in time, fractional ok
  void read(float frames, float* l, float* r) const {
    float rp = (float)w - frames; int n = (int)bl.size();
    while (rp < 0) rp += n;
    int i0 = (int)rp % n, i1 = (i0 + 1) % n; float f = rp - std::floor(rp);
    *l = bl[i0] + (bl[i1] - bl[i0]) * f; *r = br[i0] + (br[i1] - br[i0]) * f;
  }
};
static float lfo_sine(double* phase, double hz) {  // advances one sample, returns -1..1
  float v = (float)std::sin(*phase * 2 * kPi);
  *phase += hz / kRate; if (*phase >= 1) *phase -= 1;
  return v;
}

class DelayFx : public FxState {
 public:
  void process(float* l, float* r, int n, const float* p) override {
    d_.ensure(2 * kRate + 8);
    float dt = p[0] * 0.001f * kRate, fb = p[1] / 100.f, mix = p[2] / 100.f;
    for (int i = 0; i < n; ++i) {
      float dl, dr; d_.read(dt, &dl, &dr);
      d_.write(l[i] + dl * fb, r[i] + dr * fb);
      l[i] += (dl - l[i]) * mix; r[i] += (dr - r[i]) * mix;
    }
  }
 private:
  StereoDelay d_;
};
// Shared modulated-delay core for chorus/flanger.
class ModDelayFx : public FxState {
 public:
  ModDelayFx(int voices, float max_ms) : voices_(voices), max_ms_(max_ms) { ph_.resize(voices); }
  void run(float* l, float* r, int n, float rate, float depth_ms, float base_ms, float fb_pct, float mix_pct) {
    d_.ensure((int)(max_ms_ * 0.001f * kRate) + 8);
    float depth = depth_ms * 0.001f * kRate, base = base_ms * 0.001f * kRate, fb = fb_pct / 100.f, mix = mix_pct / 100.f;
    for (int i = 0; i < n; ++i) {
      float ml = 0, mr = 0;
      for (int v = 0; v < voices_; ++v) {
        float mod = lfo_sine(&ph_[v], rate * (1 + 0.13 * v)) * 0.5f + 0.5f;  // 0..1
        float dl, dr; d_.read(base + mod * depth, &dl, &dr);
        ml += dl; mr += dr;
      }
      ml /= voices_; mr /= voices_;
      d_.write(l[i] + ml * fb, r[i] + mr * fb);
      l[i] += (ml - l[i]) * mix; r[i] += (mr - r[i]) * mix;
    }
  }
 private:
  int voices_; float max_ms_; StereoDelay d_; std::vector<double> ph_;
};
class ChorusFx : public ModDelayFx {
 public:
  ChorusFx() : ModDelayFx(2, 50) {}
  void process(float* l, float* r, int n, const float* p) override { run(l, r, n, p[0], p[1], p[2], 0.f, p[3]); }
};
class FlangerFx : public ModDelayFx {
 public:
  FlangerFx() : ModDelayFx(1, 15) {}
  void process(float* l, float* r, int n, const float* p) override { run(l, r, n, p[0], p[1], 1.0f, p[2], p[3]); }  // base = 1 ms
};
class MultivoiceFx : public FxState {  // ensemble: N modulated short delays, alternating pan
 public:
  void process(float* l, float* r, int n, const float* p) override {
    int voices = std::max(2, std::min(6, (int)std::lround(p[0])));
    float sep = p[1] * 0.001f * kRate, mix = p[2] / 100.f;
    d_.ensure((int)(0.065f * kRate) + 8);
    if ((int)ph_.size() < voices) ph_.resize(voices);
    for (int i = 0; i < n; ++i) {
      float ml = 0, mr = 0;
      for (int v = 0; v < voices; ++v) {
        float mod = lfo_sine(&ph_[v], 0.3 + 0.17 * v) * 0.5f + 0.5f;
        float dl, dr; d_.read(sep * (v + 1) * (0.8f + 0.4f * mod), &dl, &dr);
        if (v % 2) { ml += dl; mr += dr * 0.3f; } else { ml += dl * 0.3f; mr += dr; }
      }
      d_.write(l[i], r[i]);
      ml /= voices; mr /= voices;
      l[i] += (ml - l[i]) * mix; r[i] += (mr - r[i]) * mix;
    }
  }
 private:
  StereoDelay d_; std::vector<double> ph_;
};
// Schroeder reverb: 4 damped combs + 2 allpass per channel, delays tuned for 48 kHz.
class ReverbFx : public FxState {
  struct Comb {
    std::vector<float> b; size_t w = 0; float store = 0;
    void init(int n) { b.assign(n, 0); w = 0; store = 0; }
    float tick(float x, float fb, float damp) {
      float y = b[w]; store = y * (1 - damp) + store * damp;
      b[w] = x + store * fb; w = (w + 1) % b.size(); return y;
    }
  };
  struct Allpass {
    std::vector<float> b; size_t w = 0;
    void init(int n) { b.assign(n, 0); w = 0; }
    float tick(float x) {
      float y = b[w]; b[w] = x + y * 0.5f; w = (w + 1) % b.size(); return y - x;
    }
  };
 public:
  ReverbFx() {
    static const int cd[4] = {1116, 1188, 1277, 1356}, ad[2] = {556, 441};
    for (int c = 0; c < 2; ++c) {
      for (int i = 0; i < 4; ++i) combs_[c][i].init(cd[i] + c * 23);
      for (int i = 0; i < 2; ++i) aps_[c][i].init(ad[i] + c * 23);
    }
  }
  void process(float* l, float* r, int n, const float* p) override {
    float size = p[0] / 100.f, damp = p[1] / 100.f * 0.9f, mix = p[2] / 100.f;
    float fb = 0.7f + 0.28f * size;
    for (int i = 0; i < n; ++i) {
      float in[2] = {l[i], r[i]}, out[2] = {0, 0};
      for (int c = 0; c < 2; ++c) {
        for (auto& cb : combs_[c]) out[c] += cb.tick(in[c] * 0.25f, fb, damp);
        for (auto& ap : aps_[c]) out[c] = ap.tick(out[c]);
      }
      l[i] += (out[0] - l[i]) * mix; r[i] += (out[1] - r[i]) * mix;
    }
  }
 private:
  Comb combs_[2][4]; Allpass aps_[2][2];
};
std::unique_ptr<FxState> make_fx_state_delay(int type) {
  switch (type) {
    case kFxDelay: return std::make_unique<DelayFx>();
    case kFxChorus: return std::make_unique<ChorusFx>();
    case kFxFlanger: return std::make_unique<FlangerFx>();
    case kFxMultivoice: return std::make_unique<MultivoiceFx>();
    case kFxReverb: return std::make_unique<ReverbFx>();
    default: return nullptr;
  }
}
}
