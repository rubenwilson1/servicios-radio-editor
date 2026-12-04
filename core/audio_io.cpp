#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_ENGINE
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MINIAUDIO_IMPLEMENTATION
#include "../third_party/miniaudio.h"
#include "audio_io.h"
#include <atomic>
#include <cstring>
namespace tk {
struct AudioIO::Impl {
  ma_context ctx; bool ctx_ok = false; bool null_backend = false;
  ma_device play, cap; bool play_on = false, cap_on = false;
  Engine* engine = nullptr; ma_pcm_rb rb; bool rb_ok = false; std::atomic<size_t> dropped{0};
  std::vector<ma_device_id> pids, cids;
  std::vector<float> scratch_l, scratch_r;
};
static void play_cb(ma_device* d, void* out, const void*, ma_uint32 n) {
  auto* p = (AudioIO::Impl*)d->pUserData; float* o = (float*)out;
  if ((size_t)n > p->scratch_l.size()) { std::memset(out, 0, n * 2 * sizeof(float)); return; }  // never allocate here
  p->engine->process(p->scratch_l.data(), p->scratch_r.data(), (int)n);
  for (ma_uint32 i = 0; i < n; ++i) { o[2 * i] = p->scratch_l[i]; o[2 * i + 1] = p->scratch_r[i]; }
}
static void cap_cb(ma_device* d, void*, const void* in, ma_uint32 n) {
  auto* p = (AudioIO::Impl*)d->pUserData; const float* src = (const float*)in; ma_uint32 left = n;
  while (left) {
    ma_uint32 k = left; void* dst; if (ma_pcm_rb_acquire_write(&p->rb, &k, &dst) != MA_SUCCESS || k == 0) { p->dropped += left; return; }
    std::memcpy(dst, src, (size_t)k * 2 * sizeof(float)); ma_pcm_rb_commit_write(&p->rb, k);
    src += (size_t)k * 2; left -= k;
  }
}
AudioIO::AudioIO() : p_(new Impl) { if (ma_context_init(nullptr, 0, nullptr, &p_->ctx) == MA_SUCCESS) p_->ctx_ok = true; else err_ = "no se pudo iniciar el sistema de audio"; }
AudioIO::~AudioIO() { stop_playback(); stop_capture(); if (p_->rb_ok) ma_pcm_rb_uninit(&p_->rb); if (p_->ctx_ok) ma_context_uninit(&p_->ctx); delete p_; }
bool AudioIO::use_null_backend_for_tests() {
  stop_playback(); stop_capture(); if (p_->ctx_ok) ma_context_uninit(&p_->ctx); p_->ctx_ok = false;
  ma_backend b = ma_backend_null; p_->ctx_ok = ma_context_init(&b, 1, nullptr, &p_->ctx) == MA_SUCCESS; return p_->ctx_ok;
}
static std::vector<DeviceInfo> list(AudioIO::Impl* p, bool capture, std::vector<ma_device_id>& ids) {
  std::vector<DeviceInfo> out; ids.clear(); if (!p->ctx_ok) return out;
  ma_device_info *pi, *ci; ma_uint32 pc, cc;
  if (ma_context_get_devices(&p->ctx, &pi, &pc, &ci, &cc) != MA_SUCCESS) return out;
  ma_device_info* a = capture ? ci : pi; ma_uint32 n = capture ? cc : pc;
  for (ma_uint32 i = 0; i < n; ++i) { out.push_back({a[i].name, a[i].isDefault != 0}); ids.push_back(a[i].id); }
  return out;
}
std::vector<DeviceInfo> AudioIO::playback_devices() { return list(p_, false, p_->pids); }
std::vector<DeviceInfo> AudioIO::capture_devices() { return list(p_, true, p_->cids); }
bool AudioIO::start_playback(Engine& e, int dev) {
  stop_playback(); if (!p_->ctx_ok) return false;
  auto devs = playback_devices(); if (dev >= (int)devs.size()) { err_ = "dispositivo de salida no válido"; return false; }
  ma_device_config c = ma_device_config_init(ma_device_type_playback);
  c.playback.format = ma_format_f32; c.playback.channels = 2; c.sampleRate = kRate; c.dataCallback = play_cb; c.pUserData = p_;
  c.periodSizeInMilliseconds = 10;
  if (dev >= 0) c.playback.pDeviceID = &p_->pids[dev];
  p_->engine = &e; p_->scratch_l.assign(8192, 0.f); p_->scratch_r.assign(8192, 0.f);
  if (ma_device_init(&p_->ctx, &c, &p_->play) != MA_SUCCESS) { err_ = "no se pudo abrir la salida de audio"; return false; }
  if (ma_device_start(&p_->play) != MA_SUCCESS) { ma_device_uninit(&p_->play); err_ = "no se pudo iniciar la salida de audio"; return false; }
  p_->play_on = true; return true;
}
void AudioIO::stop_playback() { if (p_->play_on) { ma_device_uninit(&p_->play); p_->play_on = false; } }
bool AudioIO::start_capture(int dev) {
  stop_capture(); if (!p_->ctx_ok) return false;
  if (p_->rb_ok) { ma_pcm_rb_uninit(&p_->rb); p_->rb_ok = false; }
  auto devs = capture_devices(); if (dev >= (int)devs.size()) { err_ = "dispositivo de entrada no válido"; return false; }
  ma_device_config c = ma_device_config_init(ma_device_type_capture);
  c.capture.format = ma_format_f32; c.capture.channels = 2; c.sampleRate = kRate; c.dataCallback = cap_cb; c.pUserData = p_; c.periodSizeInMilliseconds = 10;
  if (dev >= 0) c.capture.pDeviceID = &p_->cids[dev];
  if (ma_pcm_rb_init(ma_format_f32, 2, kRate * 30, nullptr, nullptr, &p_->rb) != MA_SUCCESS) { err_ = "sin memoria para grabar"; return false; }
  p_->rb_ok = true; p_->dropped = 0;
  if (ma_device_init(&p_->ctx, &c, &p_->cap) != MA_SUCCESS) { ma_pcm_rb_uninit(&p_->rb); p_->rb_ok = false; err_ = "no se pudo abrir la entrada de audio"; return false; }
  if (ma_device_start(&p_->cap) != MA_SUCCESS) { ma_device_uninit(&p_->cap); ma_pcm_rb_uninit(&p_->rb); p_->rb_ok = false; err_ = "no se pudo iniciar la entrada de audio"; return false; }
  p_->cap_on = true; return true;
}
void AudioIO::stop_capture() { if (p_->cap_on) { ma_device_uninit(&p_->cap); p_->cap_on = false; } }
size_t AudioIO::drain_capture(std::vector<float>& l, std::vector<float>& r) {
  if (!p_->rb_ok) return 0; size_t total = 0;
  for (;;) {
    ma_uint32 k = 4096; void* src; if (ma_pcm_rb_acquire_read(&p_->rb, &k, &src) != MA_SUCCESS || k == 0) break;
    const float* f = (const float*)src; for (ma_uint32 i = 0; i < k; ++i) { l.push_back(f[2 * i]); r.push_back(f[2 * i + 1]); }
    ma_pcm_rb_commit_read(&p_->rb, k); total += k;
  }
  return total;
}
size_t AudioIO::dropped() const { return p_->dropped.load(); }
}
