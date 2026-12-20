// Тест общей логики статистики (та же, что использует main.cpp).
// Сборка: g++ -std=c++17 -Wall -Wextra stats_io_test.cpp -o stats_io_test.exe
#include <iostream>
#include <sstream>
#include <string>

#include "stats_io.h"

int main() {
  // 1. Старый формат без рекорда зл/мин читается с bestGpm = 0.
  std::istringstream oldIn("5 100 7");
  RunStats oldS;
  LoadStats(oldIn, oldS);
  bool oldOk = oldS.runs == 5 && oldS.coins == 100 && oldS.bestCombo == 7 && oldS.bestGpm == 0;

  // 2. Новый формат с рекордом.
  std::istringstream newIn("6 250 9 640");
  RunStats newS;
  LoadStats(newIn, newS);
  bool newOk =
      newS.runs == 6 && newS.coins == 250 && newS.bestCombo == 9 && newS.bestGpm == 640;

  // 3. Запись строки.
  std::ostringstream out;
  SaveStats(out, newS);
  std::string line = out.str();
  bool saveOk = line == "6 250 9 640\n";

  // 4. Круговой тест: записали -> прочитали.
  std::istringstream rt(line);
  RunStats rtS;
  LoadStats(rt, rtS);
  bool rtOk = rtS.runs == 6 && rtS.coins == 250 && rtS.bestCombo == 9 && rtS.bestGpm == 640;

  // 5. Отрицательные значения подрезаются.
  std::istringstream negIn("-1 -5 -2 -9");
  RunStats negS;
  LoadStats(negIn, negS);
  bool negOk = negS.runs == 0 && negS.coins == 0 && negS.bestCombo == 0 && negS.bestGpm == 0;

  std::cout << "old format:  " << (oldOk ? "OK" : "FAIL") << '\n'
            << "new format:  " << (newOk ? "OK" : "FAIL") << '\n'
            << "save:        " << (saveOk ? "OK" : "FAIL") << " [" << line.substr(0, line.size() - 1)
            << "]\n"
            << "round-trip:  " << (rtOk ? "OK" : "FAIL") << '\n'
            << "clamp:       " << (negOk ? "OK" : "FAIL") << '\n';
  return (oldOk && newOk && saveOk && rtOk && negOk) ? 0 : 1;
}
