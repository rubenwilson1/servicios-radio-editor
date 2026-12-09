#pragma once
#include "model.h"
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
namespace tk {
constexpr int kRate = 48000;  // engine rate; sources are resampled/rejected at import (M2)
struct Source { std::vector<float> l, r; size_t frames() const { return l.size(); } };

bool read_wav(const std::string& path, Source& out, std::string* err = nullptr);          // PCM16/24/32, float32, mono/stereo, 48 kHz
bool write_wav(const std::string& path, const std::vector<float>& l, const std::vector<float>& r);  // PCM16... see .cpp: float32

// Immutable view of project + sources that the audio thread reads without locks.
struct Snapshot { Project project; std::vector<std::shared_ptr<const Source>> sources; };

// Thread-safe model: UI/UIA threads call read()/edit(); audio thread calls snapshot() (lock-free load).
class SharedModel {
 public:
  SharedModel();
  int add_source(std::shared_ptr<const Source> s);
  template <class F> void edit(F&& f) { std::lock_guard<std::mutex> g(m_); f(proj_); publish(); }
  template <class F> auto read(F&& f) const { std::lock_guard<std::mutex> g(m_); return f(proj_); }
  std::shared_ptr<const Snapshot> snapshot() const { return std::atomic_load(&snap_); }
 private:
  void publish();
  mutable std::mutex m_; Project proj_; std::vector<std::shared_ptr<const Source>> sources_;
  std::shared_ptr<const Snapshot> snap_;
};

// Stateless mixer: render [pos, pos+n) of the project into out_l/out_r (overwrites). Same result for any block split.
// With a FxPool, item and track effect chains are applied; the pool owns their per-voice state (audio thread only).
class FxPool;
void mix_block(const Snapshot& s, int64_t pos, int n, float* out_l, float* out_r, FxPool* pool = nullptr);

// Transport driven by the audio callback.
class Engine {
 public:
  explicit Engine(SharedModel& m);  // in audio.cpp: FxPool is incomplete here
  ~Engine();
  void play() { playing_ = true; } void pause() { playing_ = false; }
  void seek(int64_t frame) { pos_ = frame; }
  int64_t position() const { return pos_; } bool playing() const { return playing_; }
  void process(float* l, float* r, int n);  // audio thread; never blocks or allocates
 private:
  SharedModel& m_; std::atomic<int64_t> pos_{0}; std::atomic<bool> playing_{false};
  std::unique_ptr<FxPool> pool_;  // effect states; audio thread only
};
std::vector<float> render_all(const Snapshot& s, std::vector<float>* right, int block = 512);  // offline export
double project_length(const Project& p);
}
