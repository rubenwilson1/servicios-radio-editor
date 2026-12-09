#pragma once
#include <string>
#include <vector>
namespace tk {
constexpr int kFxMaxParams = 8;
constexpr double kPi = 3.14159265358979323846;
struct FxSlot { int type = 0; bool enabled = true; float p[kFxMaxParams] = {}; };  // plain data; DSP state lives in FxPool
struct Item { std::string name; double start = 0, length = 0; bool selected = false;
  int source = -1; double src_offset = 0; float gain = 1.f; double fade_in = 0, fade_out = 0;
  std::vector<FxSlot> fx; };
struct Track { std::string name; bool mute = false, solo = false; std::vector<Item> items; float gain = 1.f; bool armed = true;
  std::vector<FxSlot> fx; };
struct Project { std::vector<Track> tracks; int cur_track = 0, cur_item = -1; };
}
