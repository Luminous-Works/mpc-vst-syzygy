#include "lumina/tides_include.hpp"
#include "lumina/syzygy_core.hpp"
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

struct Buf { std::vector<float> l, r; };
static Buf render(syz::Core& c, int n) {
  Buf b; b.l.assign(n, 0.f); b.r.assign(n, 0.f);
  for (int i = 0; i < n; i += 128) c.process(&b.l[i], &b.r[i], std::min(128, n - i));
  return b;
}
static double binPower(const std::vector<float>& x, double hz, int from) {
  double re = 0, im = 0; const int n = (int)x.size() - from;
  for (int i = 0; i < n; ++i) {
    const double w = 0.5 - 0.5 * std::cos(2 * M_PI * i / (n - 1)), a = 2 * M_PI * hz * i / 44100.0;
    re += w * x[from + i] * std::cos(a); im += w * x[from + i] * std::sin(a);
  }
  return re * re + im * im;
}
static double centsError(const std::vector<float>& x, double target) {
  double best = 0, bestPower = -1;
  for (double c = -30; c <= 30; c += 0.25) {
    const double p = binPower(x, target * std::pow(2.0, c / 1200.0), 4410);
    if (p > bestPower) { bestPower = p; best = c; }
  }
  return best;
}
static syz::Settings dry() {
  syz::Settings s; s.chorus = 0; s.reverbMix = 0; s.moonDepth = 0; s.cutoff = 18000; s.resonance = 0; s.filterEnv = 0; s.shift = 0.5f;
  return s;
}
static void testPitch() {
  for (int note : {45, 69, 93}) {
    static syz::Core c; c.prepare(44100); c.setSettings(dry()); c.noteOn(note, 1.0f);
    const Buf b = render(c, 44100 * 2);
    const double hz = 440.0 * std::pow(2.0, (note - 69) / 12.0), e = centsError(b.l, hz);
    CHECK(std::fabs(e) <= 2.0, "note %d off by %.2f cents", note, e);
  }
}

int main() {
  testEngine();
  testPitch();
  std::printf(g_fail ? "%d FAILURES\n" : "ALL PASSED\n", g_fail);
  return g_fail ? 1 : 0;
}
