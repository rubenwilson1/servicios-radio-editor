#pragma once
#include "audio.h"
#include <string>
#include <vector>
namespace tk {
struct DeviceInfo { std::string name; bool is_default; };
class AudioIO {
 public:
  AudioIO(); ~AudioIO();
  bool use_null_backend_for_tests();  // Linux CI without sound hardware
  std::vector<DeviceInfo> playback_devices(), capture_devices();
  // device index < 0 = system default. Each returns false and sets error() on failure.
  bool start_playback(Engine& e, int device = -1);
  void stop_playback();
  bool start_capture(int device = -1);
  void stop_capture();
  // Moves recorded frames out (UI thread). Returns frames moved. dropped() counts frames lost to overruns.
  size_t drain_capture(std::vector<float>& l, std::vector<float>& r);
  size_t dropped() const; const std::string& error() const { return err_; }
 private:
  public: struct Impl; private: Impl* p_; std::string err_;
};
}
