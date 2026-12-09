#pragma once
// Built-in effects (efectos propios), v1. All DSP is our own: no external DSP libraries.
// The model stores only plain FxSlot data (immutable snapshots stay cheap); all mutable
// DSP state lives on the audio thread inside FxPool, keyed by (track, item).
#include "audio.h"
#include "model.h"
#include <map>
#include <memory>
#include <string>
#include <vector>
namespace tk {

// Effect types. Order is the order shown in the "Añadir efecto" list.
enum FxType {
  kFxGain = 0,   // Ganancia
  kFxEQ3,        // Ecualizador (3 bandas)
  kFxCompressor, // Compresor
  kFxNoiseGate,  // Puerta de ruido
  kFxDelay,      // Delay
  kFxChorus,     // Chorus
  kFxFlanger,    // Flanger
  kFxMultivoice, // Multivoz
  kFxReverb,     // Reverb
  kFxTypeCount
};

int fx_type_count();
const char* fx_type_name(int type);  // Spanish name for lists and announcements

struct FxParamDef { const char* name; float mn, mx, def; const char* unit; int decimals; };
int fx_param_count(int type);                       // <= kFxMaxParams
FxParamDef fx_param_def(int type, int idx);
FxSlot fx_default_slot(int type);
std::string fx_value_text(int type, int idx, float v);  // "-3.0 dB", "125 ms"

// One stateful processor instance. Audio thread only. p points to the slot's params (fx_param_count entries).
class FxState {
 public:
  virtual ~FxState() {}
  virtual void process(float* l, float* r, int n, const float* p) = 0;
};
std::unique_ptr<FxState> make_fx_state(int type);

// The effect chain of one item or one track: recreates a state when its slot's type changes.
class FxChainState {
 public:
  void process(float* l, float* r, int n, const std::vector<FxSlot>& fx);
 private:
  std::vector<std::pair<int, std::unique_ptr<FxState>>> states_;  // (type, state) per slot
};

// Audio-thread store: one chain state per (track, item) with effects, plus scratch buffers.
// Key: ((int64)(track + 1) << 32) | (uint32)(item + 1); item = -1 means the track chain.
class FxPool {
 public:
  FxChainState& chain(int track, int item);
  void sweep(const Project& p);  // drops chains whose track/item/effects no longer exist
  // Scratch buffers for per-item and per-track processing, grown to the largest block seen.
  void scratch(int n, float** tl, float** tr, float** il, float** ir);
 private:
  std::map<int64_t, FxChainState> chains_;
  std::vector<float> tl_, tr_, il_, ir_;
};

// Offline (destructive) processes, run on a source on the UI thread, never on the audio thread.
std::shared_ptr<Source> fx_normalize(const Source& s, float target_db);
bool fx_find_silence_trim(const Source& s, float threshold_db, size_t* first, size_t* last);  // frames of first/last non-silent sample
std::shared_ptr<Source> fx_change_speed(const Source& s, double factor);      // factor > 1 = faster and shorter
std::shared_ptr<Source> fx_change_pitch(const Source& s, double semitones);   // preserves length (WSOLA)
}
