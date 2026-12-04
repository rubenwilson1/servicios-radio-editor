#include "../core/audio_io.h"
#include <chrono>
#include <cstdio>
#include <thread>
using namespace tk;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
int main() {
  AudioIO io; CHECK(io.use_null_backend_for_tests());
  CHECK(!io.playback_devices().empty() && !io.capture_devices().empty());
  SharedModel m; Engine e(m); e.play();
  CHECK(io.start_playback(e)); CHECK(io.start_capture());
  std::this_thread::sleep_for(std::chrono::milliseconds(500));
  io.stop_playback(); io.stop_capture();
  double played = (double)e.position() / kRate; std::vector<float> l, r; size_t got = io.drain_capture(l, r);
  std::printf("played %.3fs captured %zu frames dropped %zu\n", played, got, io.dropped());
  CHECK(played > 0.3 && played < 0.8); CHECK(got > 0.3 * kRate && got < 0.8 * kRate); CHECK(l.size() == r.size() && io.dropped() == 0);
  CHECK(!io.start_playback(e, 99) && !io.error().empty());
  std::printf(fails ? "FAILED %d\n" : "ALL OK\n", fails); return fails ? 1 : 0;
}
