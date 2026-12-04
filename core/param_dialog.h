#pragma once
#include <string>
#include <vector>
namespace tk {
// Abstract source of plugin parameters (a VST3 IEditController adapter will implement this).
struct ParamSource {
  virtual ~ParamSource() = default;
  virtual int count() const = 0;
  virtual std::string name(int i) const = 0;
  virtual double get(int i) const = 0;               // normalized 0..1
  virtual void set(int i, double v) = 0;
  virtual std::string text(int i, double v) const = 0;  // plugin's own display string
  virtual int steps(int i) const = 0;                // 0 = continuous
};
struct ParamDialog {
  ParamSource* src; int cur = 0;
  std::string announce() const;
  void next(), prev(), first(), last();
  std::string adjust(int dir, bool fine);  // returns spoken value
  std::string jump(bool to_max);
  int find_prefix(const std::string& prefix, int from) const;
};
// Mock plugin for tests and the prototype.
struct MockPlugin : ParamSource {
  std::vector<std::string> names{"Ganancia", "Umbral", "Ratio", "Ataque", "Bypass"};
  std::vector<double> vals{0.5, 0.25, 0.4, 0.1, 0.0};
  int count() const override { return (int)names.size(); }
  std::string name(int i) const override { return names[i]; }
  double get(int i) const override { return vals[i]; }
  void set(int i, double v) override { vals[i] = v < 0 ? 0 : v > 1 ? 1 : v; }
  std::string text(int i, double v) const override;
  int steps(int i) const override { return i == 4 ? 1 : 0; }
};
}
