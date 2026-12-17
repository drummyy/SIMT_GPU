// Render the normative fixed-point image (raymarch_app.md) and write:
//   <out.bin>     RM-HASH-1 byte stream (W*H*4 bytes, words little-endian)
//   <out.sha256>  RM-HASH-3 format: 64 lowercase hex chars + "\n"
// Usage: render_fixed <W: 32|128> <out.bin> <out.sha256>
// Exit 0 on success; 2 on an FX-APP-3/5/6 event (FX-APP-2: nothing is
// written); 1 on usage or I/O errors.
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <iostream>
#include <string>

#include "raymarch.hpp"
#include "sha256.hpp"

int main(int argc, char **argv) {
  if (argc != 4) {
    std::cerr << "usage: render_fixed <W: 32|128> <out.bin> <out.sha256>\n";
    return 1;
  }
  rm::ImageConfig cfg{};
  try {
    cfg = rm::config_for_width(std::atoi(argv[1]));
  } catch (const std::exception &e) {
    std::cerr << "render_fixed: " << e.what() << "\n";
    return 1;
  }

  std::vector<rm::PixelResult> pixels;
  try {
    pixels = rm::render_fixed(cfg);
  } catch (const fx::FxEvent &e) {
    std::cerr << "render_fixed: FAILED (" << cfg.name << ", W=" << cfg.w
              << "): " << e.what() << "\n"
              << "render_fixed: image is not usable as a golden (FX-APP-4); "
                 "no output written\n";
    return 2;
  }

  const std::vector<std::uint8_t> bytes = rm::framebuffer_bytes(pixels);
  const std::string hex = sha::to_hex(sha::sha256(bytes));

  {
    std::ofstream f(argv[2], std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char *>(bytes.data()),
            static_cast<std::streamsize>(bytes.size()));
    if (!f) {
      std::cerr << "render_fixed: cannot write " << argv[2] << "\n";
      return 1;
    }
  }
  {
    std::ofstream f(argv[3], std::ios::binary | std::ios::trunc);
    f << hex << '\n';
    if (!f) {
      std::cerr << "render_fixed: cannot write " << argv[3] << "\n";
      return 1;
    }
  }

  int hit = 0, miss = 0, exh = 0;
  for (const rm::PixelResult &p : pixels) {
    hit += p.outcome == rm::Outcome::Hit;
    miss += p.outcome == rm::Outcome::Miss;
    exh += p.outcome == rm::Outcome::Exhausted;
  }
  std::cout << cfg.name << " W=H=" << cfg.w << " bytes=" << bytes.size()
            << " HIT=" << hit << " MISS=" << miss << " EXHAUSTED=" << exh
            << " FX-APP events=0\n"
            << hex << "  " << argv[2] << "\n";
  return 0;
}
