#pragma once
#include "layout.h"
#include <string>
#include <vector>
namespace tk {
enum class Role { Timeline, Track, Item };
struct AccNode {
  Role role; std::string name; std::string value; Rect rect;
  bool selected = false, focused = false; std::vector<AccNode> children;
};
std::string fmt_time(double sec);  // "1 min 05,5 s"
AccNode build_tree(const Project& p, const View& v, int width);
// Spoken text for the current focus (what we send to NVDA).
std::string announce_focus(const Project& p);
// Keyboard model. Returns true if focus changed.
bool nav_next_track(Project& p); bool nav_prev_track(Project& p);
bool nav_next_item(Project& p); bool nav_prev_item(Project& p);
}
