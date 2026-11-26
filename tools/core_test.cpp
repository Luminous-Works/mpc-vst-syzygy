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

static float rms(const std::vector<float>& x, int from) { double s = 0; for (size_t i = from; i < x.size(); ++i) s += (double)x[i] * x[i]; return (float)std::sqrt(s / (x.size() - from)); }
static void testVoices() {
  static syz::Core c; c.prepare(44100); syz::Settings s = dry(); s.release = 0.05f; c.setSettings(s);
  for (int i = 0; i < 12; ++i) c.noteOn(48 + i, 1.0f);
  render(c, 4410); CHECK(c.activeVoices() == 8, "voices %d", c.activeVoices());
  for (int i = 0; i < 12; ++i) c.noteOff(48 + i);
  render(c, 44100); CHECK(c.activeVoices() == 0, "stuck voices %d", c.activeVoices());
  c.sustain(true); c.noteOn(60, 1); c.noteOff(60); render(c, 44100); CHECK(c.activeVoices() == 1, "pedal");
  c.sustain(false); render(c, 44100); CHECK(c.activeVoices() == 0, "pedal release");
  c.noteOn(60, 1); c.allNotesOff(); const Buf t = render(c, 88200); CHECK(rms(t.l, 66150) < 1e-4f, "tail %g", rms(t.l, 66150));
  // A note released while its voice is still being stolen must not stick.
  for (int i = 0; i < 8; ++i) c.noteOn(40 + i, 1);
  c.noteOn(90, 1); c.noteOff(90);
  for (int i = 0; i < 8; ++i) c.noteOff(40 + i);
  render(c, 44100); CHECK(c.activeVoices() == 0, "steal stuck %d", c.activeVoices());
}
static void testSafety() {
  static syz::Core c; c.prepare(44100); uint32_t seed = 7;
  auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return (float)(seed >> 8) / 16777216.0f; };
  for (int k = 0; k < 400; ++k) {
    syz::Settings s; s.relation = (int)(rnd() * 2.999f); s.shape = rnd(); s.slope = rnd(); s.smooth = rnd(); s.shift = rnd(); s.spread = rnd();
    s.coarse = rnd() * 48 - 24; s.cutoff = 20 + rnd() * 17980; s.resonance = rnd(); s.filterEnv = rnd(); s.moonDepth = rnd();
    s.moonSync = (int)(rnd() * 7.999f); s.chorus = rnd(); s.reverbMix = rnd(); s.reverbSize = rnd(); s.level = 1;
    c.setSettings(s); c.noteOn(12 + (int)(rnd() * 108), rnd()); if (rnd() < 0.5f) c.noteOff(12 + (int)(rnd() * 108));
    const Buf b = render(c, 1024);
    for (int i = 0; i < 1024; ++i) CHECK(std::isfinite(b.l[i]) && std::fabs(b.l[i]) <= 1.0f && std::isfinite(b.r[i]) && std::fabs(b.r[i]) <= 1.0f, "bad sample at sweep %d", k);
    if (g_fail > 20) return;
  }
}
static void testDc() {
  for (int rel = 0; rel < 3; ++rel) {
    static syz::Core c; c.prepare(44100); syz::Settings s = dry(); s.relation = rel; s.slope = 0.1f; s.smooth = 0.9f; c.setSettings(s); c.noteOn(57, 1);
    const Buf b = render(c, 88200); double m = 0; for (int i = 44100; i < 88200; ++i) m += b.l[i];
    CHECK(std::fabs(m / 44100) < 0.005, "dc %f in relation %d", m / 44100, rel);
    CHECK(rms(b.l, 44100) > 0.01f, "relation %d is silent", rel);
  }
}

static void testRatio() {            // table index 18 is {1, 2, 3, 4}; shift = (index + 0.5) / 21
  static syz::Core c; c.prepare(44100); syz::Settings s = dry(); s.relation = syz::Ratio; s.shift = 18.5f / 21.0f; s.spread = 0; c.setSettings(s); c.noteOn(57, 1);
  const Buf b = render(c, 88200);
  for (int h = 1; h <= 4; ++h) CHECK(binPower(b.l, 220.0 * h, 4410) > 20.0 * binPower(b.l, 220.0 * h + 55.0, 4410), "missing partial %d", h);
}
static void testOrbitNeverSilent() {
  for (int k = 0; k <= 20; ++k) {
    static syz::Core c; c.prepare(44100); syz::Settings s = dry(); s.relation = syz::Orbit; s.shift = k / 20.0f; c.setSettings(s); c.noteOn(57, 1);
    const Buf b = render(c, 22050); CHECK(rms(b.l, 4410) + rms(b.r, 4410) > 0.02f, "orbit silent at shift %d/20", k);
  }
}
static Buf moonRun() {
  static syz::Core c; syz::Settings s; s.moonDepth = 1; s.moonSync = 3; c.setSettings(s); c.prepare(44100); c.noteOn(57, 1);
  Buf all; double ppq = 8.0;
  for (int k = 0; k < 400; ++k) {
    c.setTransport({true, true, ppq, 120}); const Buf b = render(c, 128); ppq += 128.0 / 44100 * 2;
    all.l.insert(all.l.end(), b.l.begin(), b.l.end()); all.r.insert(all.r.end(), b.r.begin(), b.r.end());
  }
  return all;
}
static void testMoonRepeatable() {
  const Buf a = moonRun(), b = moonRun();
  for (size_t i = 0; i < a.l.size(); ++i) if (a.l[i] != b.l[i] || a.r[i] != b.r[i]) { CHECK(false, "moon differs at %zu", i); break; }
}

int main() {
  testEngine();
  testPitch();
  testVoices();
  testSafety();
  testDc();
  testRatio();
  testOrbitNeverSilent();
  testMoonRepeatable();
  std::printf(g_fail ? "%d FAILURES\n" : "ALL PASSED\n", g_fail);
  return g_fail ? 1 : 0;
}
