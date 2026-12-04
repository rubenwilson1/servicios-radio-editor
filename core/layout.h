#pragma once
#include "model.h"
namespace tk {
struct Rect { int x, y, w, h; };
struct View { double pixels_per_sec = 50; int track_h = 60, header_w = 0; };
// Single source of geometry: both the painter and the accessibility tree use these.
inline Rect track_rect(const View& v, int ti, int width) { return {0, ti * v.track_h, width, v.track_h}; }
inline Rect item_rect(const View& v, int ti, const Item& it) {
  return {(int)(it.start * v.pixels_per_sec), ti * v.track_h + 4, (int)(it.length * v.pixels_per_sec), v.track_h - 8};
}
}
