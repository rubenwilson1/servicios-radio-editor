#pragma once
#include <string>
#include <vector>
namespace tk {
struct Item { std::string name; double start = 0, length = 0; bool selected = false;
  int source = -1; double src_offset = 0; float gain = 1.f; double fade_in = 0, fade_out = 0; };
struct Track { std::string name; bool mute = false, solo = false; std::vector<Item> items; float gain = 1.f; };
struct Project { std::vector<Track> tracks; int cur_track = 0, cur_item = -1; };
}
