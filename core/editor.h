#pragma once
#include "audio.h"
#include <optional>
#include <utility>
#include <vector>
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
  // Multi-track editing: one (track, item) pair per armed track. Each call is a single undo step.
  std::string copy_multi(const std::vector<std::pair<int, int>>& sel);
  std::string cut_multi(const std::vector<std::pair<int, int>>& sel);
  std::string remove_multi(const std::vector<std::pair<int, int>>& sel);
  std::string paste_multi(double at, const std::vector<bool>& armed);  // pastes each copied item on its source track if armed
  // Offline processes (destructive on the source; a single undo step each). Empty string = nothing done.
  std::string normalize_item(int t, int i, float target_db);
  std::string trim_silence(int t, int i, float threshold_db);
  std::string change_speed(int t, int i, double factor);     // factor > 1 = faster
  std::string change_pitch(int t, int i, double semitones);  // preserves length
  std::string undo(); std::string redo();
  bool can_undo() const { return !undo_.empty(); } bool can_redo() const { return !redo_.empty(); }
 private:
  bool ok(const Project& p, int t, int i) const { return t >= 0 && t < (int)p.tracks.size() && i >= 0 && i < (int)p.tracks[t].items.size(); }
  template <class F> std::string apply(const char* label, F&& f);
  SharedModel& m_; std::vector<std::pair<std::string, Project>> undo_, redo_; std::optional<Item> clip_;
  std::vector<std::pair<int, Item>> clip_multi_;  // (source track, item)
};
}
