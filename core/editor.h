#pragma once
#include "audio.h"
#include <optional>
namespace tk {
// All user edits go through Editor: each one is a single undo step and returns a short spoken result ("" = nothing done).
class Editor {
 public:
  explicit Editor(SharedModel& m) : m_(m) {}
  std::string split(int t, int i, double at);          // at = absolute project time
  std::string remove(int t, int i);
  std::string copy(int t, int i);
  std::string cut(int t, int i);
  std::string paste(int t, double at);                  // pastes clipboard item on track t
  std::string duplicate(int t, int i);                  // right after the original
  std::string move(int t, int i, double delta);         // seconds; clamps at 0
  std::string set_fades(int t, int i, double in, double out);
  std::string undo(); std::string redo();
  bool can_undo() const { return !undo_.empty(); } bool can_redo() const { return !redo_.empty(); }
 private:
  bool ok(const Project& p, int t, int i) const { return t >= 0 && t < (int)p.tracks.size() && i >= 0 && i < (int)p.tracks[t].items.size(); }
  template <class F> std::string apply(const char* label, F&& f);
  SharedModel& m_; std::vector<std::pair<std::string, Project>> undo_, redo_; std::optional<Item> clip_;
};
}
