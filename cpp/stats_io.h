// Общая строка статистики в gold_runner_save.txt: runs coins bestCombo bestGpm.
// Последнее поле необязательное: старые сохранения читаются как bestGpm = 0.
#pragma once

#include <algorithm>
#include <istream>
#include <ostream>

struct RunStats {
  int runs = 0;
  int coins = 0;
  int bestCombo = 0;
  int bestGpm = 0;
};

inline void LoadStats(std::istream& in, RunStats& s) {
  int v = 0;
  if (in >> v) s.runs = std::max(0, v);
  if (in >> v) s.coins = std::max(0, v);
  if (in >> v) s.bestCombo = std::max(0, v);
  if (in >> v) s.bestGpm = std::max(0, v);
}

inline void SaveStats(std::ostream& out, const RunStats& s) {
  out << s.runs << ' ' << s.coins << ' ' << s.bestCombo << ' ' << s.bestGpm << '\n';
}
