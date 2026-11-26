#include "lumina/tides_include.hpp"
#include <cstdio>
#include <vector>

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static void testEngine() {
  static tides::PolySlopeGenerator g;
  g.Init();
  stmlib::GateFlags gate[16] = {};
  tides::PolySlopeGenerator::OutputSample out[16];
  float peak = 0.0f;
  for (int b = 0; b < 2000; ++b) {
    g.Render(tides::RAMP_MODE_LOOPING, tides::OUTPUT_MODE_SLOPE_PHASE, tides::RANGE_AUDIO,
             220.0f / 44100.0f, 0.5f, 0.5f, 0.5f, 0.5f, gate, nullptr, out, 16);
    for (int i = 0; i < 16; ++i) for (int c = 0; c < 4; ++c) {
      CHECK(std::isfinite(out[i].channel[c]), "nan");
      peak = std::max(peak, std::fabs(out[i].channel[c]));
    }
  }
  CHECK(peak > 3.0f && peak < 6.5f, "looping peak %f, expected about 5", peak);
}

int main() {
  testEngine();
  std::printf(g_fail ? "%d FAILURES\n" : "ALL PASSED\n", g_fail);
  return g_fail ? 1 : 0;
}
