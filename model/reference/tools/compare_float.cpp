// Compare the non-normative float renderer (RM-ROLE-3) with the fixed-point
// renderer. Informative only: this never decides pass/fail of anything.
// Usage: compare_float <W: 32|128>
#include <cstdlib>
#include <exception>
#include <iostream>

#include "raymarch.hpp"

int main(int argc, char **argv) {
  if (argc != 2) {
    std::cerr << "usage: compare_float <W: 32|128>\n";
    return 1;
  }
  rm::ImageConfig cfg{};
  std::vector<rm::PixelResult> fixd;
  try {
    cfg = rm::config_for_width(std::atoi(argv[1]));
    fixd = rm::render_fixed(cfg);
  } catch (const std::exception &e) {
    std::cerr << "compare_float: " << e.what() << "\n";
    return 2;
  }
  const std::vector<rm::PixelResult> flt = rm::render_float(cfg);

  int differing = 0, max_diff = 0, class_disagree = 0, step_disagree = 0;
  int confusion[3][3] = {};
  for (std::size_t k = 0; k < fixd.size(); ++k) {
    const int g0 = static_cast<int>(fixd[k].word & 0xFFu);
    const int g1 = static_cast<int>(flt[k].word & 0xFFu);
    const int diff = g0 > g1 ? g0 - g1 : g1 - g0;
    differing += diff != 0;
    max_diff = diff > max_diff ? diff : max_diff;
    const int a = static_cast<int>(fixd[k].outcome);
    const int b = static_cast<int>(flt[k].outcome);
    confusion[a][b]++;
    class_disagree += a != b;
    step_disagree += (a == b && fixd[k].outcome == rm::Outcome::Hit &&
                      fixd[k].step != flt[k].step);
  }

  std::cout << cfg.name << " W=H=" << cfg.w << " pixels=" << fixd.size() << "\n"
            << "  differing gray pixels:      " << differing << "\n"
            << "  max |gray_fixed - gray_flt|: " << max_diff << "\n"
            << "  class disagreements:        " << class_disagree << "\n"
            << "  HIT/HIT with different step: " << step_disagree << "\n"
            << "  confusion (rows fixed, cols float): HIT MISS EXHAUSTED\n";
  const rm::Outcome all[3] = {rm::Outcome::Hit, rm::Outcome::Miss,
                              rm::Outcome::Exhausted};
  for (int a = 0; a < 3; ++a) {
    std::cout << "    " << rm::outcome_name(all[a]) << ":";
    for (int b = 0; b < 3; ++b) {
      std::cout << " " << confusion[a][b];
    }
    std::cout << "\n";
  }
  return 0;
}
