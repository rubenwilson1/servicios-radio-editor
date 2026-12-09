#pragma once
// NVDA-first modal dialogs for built-in effects: only native controls with real focus.
#ifndef NOMINMAX
#define NOMINMAX  // keep std::min/std::max usable under windows.h (MSVC)
#endif
#include "../core/audio.h"
#include "../core/editor.h"
#include <functional>
#include <string>
#include <utility>
#include <vector>
#include <windows.h>
namespace sre {
// Effect chain of the focused item (item >= 0) or of the whole track (item = -1).
void fx_chain_dialog(HWND parent, tk::SharedModel& m, int track, int item);
// Offline processes (normalize, trim silence, speed, pitch) applied to each (track, item) in sel.
// Returns the text to announce after closing ("" = cancelled / nothing done).
std::string process_dialog(HWND parent, tk::SharedModel& m, tk::Editor& e, const std::vector<std::pair<int, int>>& sel);
}
