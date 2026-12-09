#include "fx.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace tk {
static float db2g(float db) { return std::pow(10.f, db / 20.f); }

// ---- Metadata ----
static const char* kNames[kFxTypeCount] = {
  "Ganancia", "Ecualizador", "Compresor", "Puerta de ruido", "Delay", "Chorus", "Flanger", "Multivoz", "Reverb"
};
struct FxParams { int n; FxParamDef d[kFxMaxParams]; };
static const FxParams kParams[kFxTypeCount] = {
  /* Gain */       { 1, {{"Ganancia", -60, 24, 0, "dB", 1}} },
  /* EQ3 */        { 3, {{"Graves", -24, 24, 0, "dB", 1}, {"Medios", -24, 24, 0, "dB", 1}, {"Agudos", -24, 24, 0, "dB", 1}} },
  /* Compressor */ { 5, {{"Umbral", -60, 0, -20, "dB", 1}, {"Proporción", 1, 20, 4, ": 1", 1}, {"Ataque", 1, 100, 10, "ms", 0}, {"Liberación", 10, 1000, 200, "ms", 0}, {"Ganancia", 0, 24, 0, "dB", 1}} },
  /* Noise gate */ { 4, {{"Umbral", -80, 0, -50, "dB", 1}, {"Ataque", 1, 100, 5, "ms", 0}, {"Liberación", 10, 1000, 100, "ms", 0}, {"Reducción", -80, 0, -80, "dB", 1}} },
  /* Delay */      { 3, {{"Tiempo", 1, 2000, 350, "ms", 0}, {"Retroalimentación", 0, 90, 30, "%", 0}, {"Mezcla", 0, 100, 30, "%", 0}} },
  /* Chorus */     { 4, {{"Velocidad", 0.1f, 5, 0.8f, "Hz", 2}, {"Profundidad", 0, 15, 6, "ms", 1}, {"Retardo", 5, 30, 15, "ms", 1}, {"Mezcla", 0, 100, 40, "%", 0}} },
  /* Flanger */    { 4, {{"Velocidad", 0.05f, 2, 0.3f, "Hz", 2}, {"Profundidad", 0, 5, 2.5f, "ms", 1}, {"Retroalimentación", 0, 90, 40, "%", 0}, {"Mezcla", 0, 100, 50, "%", 0}} },
  /* Multivoice */ { 3, {{"Voces", 2, 6, 3, "", 0}, {"Separación", 5, 60, 20, "ms", 0}, {"Mezcla", 0, 100, 40, "%", 0}} },
  /* Reverb */     { 3, {{"Tamaño", 10, 100, 50, "%", 0}, {"Amortiguación", 0, 100, 40, "%", 0}, {"Mezcla", 0, 100, 30, "%", 0}} },
};
int fx_type_count() { return kFxTypeCount; }
const char* fx_type_name(int type) { return type >= 0 && type < kFxTypeCount ? kNames[type] : "Efecto"; }
int fx_param_count(int type) { return type >= 0 && type < kFxTypeCount ? kParams[type].n : 0; }
FxParamDef fx_param_def(int type, int idx) {
  static const FxParamDef none{"", 0, 1, 0, "", 1};
  if (type < 0 || type >= kFxTypeCount || idx < 0 || idx >= kParams[type].n) return none;
  return kParams[type].d[idx];
}
FxSlot fx_default_slot(int type) { FxSlot s; s.type = type; for (int i = 0; i < fx_param_count(type); ++i) s.p[i] = fx_param_def(type, i).def; return s; }
std::string fx_value_text(int type, int idx, float v) {
  FxParamDef d = fx_param_def(type, idx); char b[64];
  std::snprintf(b, sizeof b, "%.*f%s%s", d.decimals, (double)v, d.unit[0] ? " " : "", d.unit);
  return b;
}

// ---- Shared DSP helpers ----
struct Biquad {  // RBJ cookbook
  double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
  float tick(float x) { double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return (float)y; }
  void reset() { z1 = z2 = 0; }
  void set(double b0_, double b1_, double b2_, double a0, double a1_, double a2_) { b0 = b0_ / a0; b1 = b1_ / a0; b2 = b2_ / a0; a1 = a1_ / a0; a2 = a2_ / a0; }
  void lowshelf(double f0, double dbg) {
    double A = std::pow(10.0, dbg / 40), w = 2 * kPi * f0 / kRate, cw = std::cos(w), al = std::sin(w) / 2 * std::sqrt(2);
    double s = 2 * std::sqrt(A) * al;
    set(A * ((A + 1) - (A - 1) * cw + s), 2 * A * ((A - 1) - (A + 1) * cw), A * ((A + 1) - (A - 1) * cw - s),
        (A + 1) + (A - 1) * cw + s, -2 * ((A - 1) + (A + 1) * cw), (A + 1) + (A - 1) * cw - s);
  }
  void highshelf(double f0, double dbg) {
    double A = std::pow(10.0, dbg / 40), w = 2 * kPi * f0 / kRate, cw = std::cos(w), al = std::sin(w) / 2 * std::sqrt(2);
    double s = 2 * std::sqrt(A) * al;
    set(A * ((A + 1) + (A - 1) * cw + s), -2 * A * ((A - 1) + (A + 1) * cw), A * ((A + 1) + (A - 1) * cw - s),
        (A + 1) - (A - 1) * cw + s, 2 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - s);
  }
  void peak(double f0, double q, double dbg) {
    double A = std::pow(10.0, dbg / 40), w = 2 * kPi * f0 / kRate, cw = std::cos(w), al = std::sin(w) / (2 * q);
    set(1 + al * A, -2 * cw, 1 - al * A, 1 + al / A, -2 * cw, 1 - al / A);
  }
};
// Smoothed level follower (attack/release on a linear envelope).
struct Follower {
  float env = 0;
  float tick(float x, float atk, float rel) {  // coefficients per sample
    env = x > env ? env + atk * (x - env) : env + rel * (x - env);
    return env;
  }
};
static float coef_ms(float ms) { return 1.f - std::exp(-1.f / (0.001f * ms * kRate)); }

// ---- Simple effects ----
class GainFx : public FxState {
 public:
  void process(float* l, float* r, int n, const float* p) override {
    float g = db2g(p[0]); for (int i = 0; i < n; ++i) { l[i] *= g; r[i] *= g; }
  }
};
class EQ3Fx : public FxState {
 public:
  void process(float* l, float* r, int n, const float* p) override {
    if (p[0] != last_[0] || p[1] != last_[1] || p[2] != last_[2]) {
      last_[0] = p[0]; last_[1] = p[1]; last_[2] = p[2];
      for (int c = 0; c < 2; ++c) { lo_[c].lowshelf(200, p[0]); mid_[c].peak(1000, 1.0, p[1]); hi_[c].highshelf(6000, p[2]); }
    }
    for (int i = 0; i < n; ++i) {
      l[i] = hi_[0].tick(mid_[0].tick(lo_[0].tick(l[i])));
      r[i] = hi_[1].tick(mid_[1].tick(lo_[1].tick(r[i])));
    }
  }
 private:
  Biquad lo_[2], mid_[2], hi_[2]; float last_[3] = {-999, -999, -999};
};
class CompressorFx : public FxState {
 public:
  void process(float* l, float* r, int n, const float* p) override {
    float atk = coef_ms(p[2]), rel = coef_ms(p[3]), mk = db2g(p[4]);
    float ratio = std::max(1.f, p[1]);
    for (int i = 0; i < n; ++i) {
      float x = std::max(std::fabs(l[i]), std::fabs(r[i]));
      float env = f_.tick(x, atk, rel);
      float env_db = 20.f * std::log10(env + 1e-9f);
      float over = env_db - p[0], gr = over > 0 ? over * (1.f - 1.f / ratio) : 0.f;
      float g = db2g(-gr) * mk;
      l[i] *= g; r[i] *= g;
    }
  }
 private:
  Follower f_;
};
class NoiseGateFx : public FxState {
 public:
  void process(float* l, float* r, int n, const float* p) override {
    float atk = coef_ms(p[1]), rel = coef_ms(p[2]), floor_g = db2g(p[3]);
    for (int i = 0; i < n; ++i) {
      float x = std::max(std::fabs(l[i]), std::fabs(r[i]));
      float env = f_.tick(x, atk, rel);
      float env_db = 20.f * std::log10(env + 1e-9f);
      float target = env_db > p[0] ? 1.f : floor_g;
      g_ += (target > g_ ? atk : rel) * (target - g_);
      l[i] *= g_; r[i] *= g_;
    }
  }
 private:
  Follower f_; float g_ = 0;
};
std::unique_ptr<FxState> make_fx_state_simple(int type) {
  switch (type) {
    case kFxGain: return std::make_unique<GainFx>();
    case kFxEQ3: return std::make_unique<EQ3Fx>();
    case kFxCompressor: return std::make_unique<CompressorFx>();
    case kFxNoiseGate: return std::make_unique<NoiseGateFx>();
    default: return nullptr;
  }
}
std::unique_ptr<FxState> make_fx_state_delay(int type);
std::unique_ptr<FxState> make_fx_state(int type) {
  if (auto s = make_fx_state_simple(type)) return s;
  return make_fx_state_delay(type);
}
void FxChainState::process(float* l, float* r, int n, const std::vector<FxSlot>& fx) {
  if (states_.size() != fx.size()) states_.resize(fx.size());
  for (size_t i = 0; i < fx.size(); ++i) {
    if (!fx[i].enabled) continue;
    if (!states_[i].second || states_[i].first != fx[i].type) { states_[i].second = make_fx_state(fx[i].type); states_[i].first = fx[i].type; }
    if (states_[i].second) states_[i].second->process(l, r, n, fx[i].p);
  }
}
FxChainState& FxPool::chain(int track, int item) { return chains_[((int64_t)(track + 1) << 32) | (uint32_t)(item + 1)]; }
void FxPool::sweep(const Project& p) {
  for (auto it = chains_.begin(); it != chains_.end();) {
    int ti = (int)(it->first >> 32) - 1, ii = (int)(uint32_t)(it->first & 0xFFFFFFFF) - 1;
    bool keep = ti >= 0 && ti < (int)p.tracks.size() &&
      (ii == -1 ? !p.tracks[ti].fx.empty() : (ii < (int)p.tracks[ti].items.size() && !p.tracks[ti].items[ii].fx.empty()));
    if (!keep) it = chains_.erase(it); else ++it;
  }
}
void FxPool::scratch(int n, float** tl, float** tr, float** il, float** ir) {
  if ((int)tl_.size() < n) { tl_.resize(n); tr_.resize(n); il_.resize(n); ir_.resize(n); }
  *tl = tl_.data(); *tr = tr_.data(); *il = il_.data(); *ir = ir_.data();
}
}
