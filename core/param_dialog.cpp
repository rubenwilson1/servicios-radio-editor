#include "param_dialog.h"
#include <cstdio>
#include <cctype>
namespace tk {
std::string MockPlugin::text(int i, double v) const {
  char b[48];
  if (i == 4) return v >= 0.5 ? "activado" : "desactivado";
  if (i == 0) std::snprintf(b, sizeof b, "%.1f dB", -60 + v * 72);
  else std::snprintf(b, sizeof b, "%.0f %%", v * 100);
  return b;
}
std::string ParamDialog::announce() const {
  if (src->count() == 0) return "Sin parámetros";
  return src->name(cur) + ", " + src->text(cur, src->get(cur)) + ", " + std::to_string(cur + 1) + " de " + std::to_string(src->count());
}
void ParamDialog::next() { if (cur + 1 < src->count()) cur++; }
void ParamDialog::prev() { if (cur > 0) cur--; }
void ParamDialog::first() { cur = 0; }
void ParamDialog::last() { if (src->count()) cur = src->count() - 1; }
std::string ParamDialog::adjust(int dir, bool fine) {
  int n = src->steps(cur); double step = n ? 1.0 / n : (fine ? 0.005 : 0.02);
  src->set(cur, src->get(cur) + dir * step);
  return src->text(cur, src->get(cur));
}
std::string ParamDialog::jump(bool to_max) { src->set(cur, to_max ? 1 : 0); return src->text(cur, src->get(cur)); }
int ParamDialog::find_prefix(const std::string& pre, int from) const {
  int n = src->count();
  for (int k = 1; k <= n; ++k) {
    int i = (from + k) % n; std::string s = src->name(i);
    if (s.size() >= pre.size()) { bool ok = true; for (size_t j = 0; j < pre.size(); ++j) if (std::tolower((unsigned char)s[j]) != std::tolower((unsigned char)pre[j])) { ok = false; break; } if (ok) return i; }
  }
  return -1;
}
}
