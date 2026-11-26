# SYZYGY MPC Instrument Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans (or superpowers:subagent-driven-development) to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build SYZYGY 0.1, the 8-voice MPC instrument in `docs/superpowers/specs/2026-11-26-syzygy-design.md`, passing every PC-side test.

**Architecture:** Unmodified Tides 2 and stmlib files are vendored under `src/` and compiled through one wrapper unit. A host-independent core (`src/lumina/syzygy_core.hpp`) owns voices, Moon, filter and effects. `src/Syzygy.cpp` only maps SDK parameters and MIDI to the core.

**Tech Stack:** C++17, MPC Plugin SDK (`../mpc-plugin-builder-sdk`, read-only), its zig toolchain, Python 3 + Pillow for the skin.

## Global Constraints
- Never edit the SDK sources or the Mutable archive. Never build another project. (`build.py` may refresh its own cache in the SDK's `.sdk-tools/`.)
- Identity is permanent: uid `SyZg`, catalog id `syzygy`, parameter ids and order. Parameter 0 is Level (the host nudges it).
- `plugin.json` name `SYZYGY`, manufacturer `Lumina Aerospace LLC`; both must equal `PluginInfo`.
- No "Mutable Instruments" or "Tides" in product name, panel, summary or tags. Credit goes in README and notices.
- No allocation, locks or I/O in `process()`; libm calls happen once per 16-sample chunk, never per sample.
- 0 compiler warnings. Commit after every task with a full message ending `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`.
- No GitHub repo, release or catalog PR without Tony's separate go-ahead.
- Layout change from spec section 7: vendored code lives in `src/tides2/` and `src/stmlib/`, not `third_party/`, because `build.py` only adds `-Isrc` and compiles `src/*.cpp`.

Shell setup (Git Bash, from the project folder):
```bash
SDK="../mpc-plugin-builder-sdk"
ZIGPY="$SDK/.sdk-tools/zigenv/Scripts/python.exe"
cxx() { "$ZIGPY" -m ziglang c++ -std=c++17 -O2 -Wall -Wextra -target x86_64-windows-gnu -Isrc "$@"; }
```

## Files
| File | Job |
|---|---|
| `src/tides2/`, `src/stmlib/` | vendored sources, unmodified |
| `src/vendor_tides.cpp` | the only unit that compiles vendored `.cc` files |
| `src/lumina/tides_include.hpp` | defines `TEST`, includes the generator |
| `src/lumina/syzygy_core.hpp` | settings, voices, Moon, filter, effects |
| `src/lumina/programs.hpp` | 24 factory programs |
| `src/Syzygy.cpp` | SDK wrapper |
| `tools/core_test.cpp`, `tools/test.sh`, `tools/measure.cpp` | PC tests and measurements |
| `plugin.json`, `ui.json`, `tools/make_sea_skin.py`, `skins/` | identity and screen |

---

### Task 1: Vendor the engine and prove it runs on the PC

**Files:** Create `src/tides2/*`, `src/stmlib/*`, `src/lumina/tides_include.hpp`, `src/vendor_tides.cpp`, `tools/core_test.cpp`, `tools/test.sh`, `THIRD_PARTY_NOTICES.md`.
**Interfaces:** Produces `tides::PolySlopeGenerator` via `#include "lumina/tides_include.hpp"`.

- [ ] **Step 1: Copy Tides 2 from the local archive**
```bash
SRC="/c/Users/Tyrone Cunningham/Dropbox/FLAMEKEEPERS/brands/Mutable Instruments/source_code/eurorack/tides2"
mkdir -p src/tides2/ramp
for f in poly_slope_generator.h poly_slope_generator.cc ramp_generator.h ramp_shaper.h resources.h resources.cc ramp/ratio.h; do cp "$SRC/$f" "src/tides2/$f"; done
```
- [ ] **Step 2: Download six stmlib files at a pinned commit** (github.com/pichenettes/stmlib, a few KB each)
```bash
C=d18def816c51d1da0c108236928b2bbd25c17481
mkdir -p src/stmlib/dsp src/stmlib/utils
for f in stmlib.h dsp/dsp.h dsp/polyblep.h dsp/parameter_interpolator.h dsp/hysteresis_quantizer.h utils/gate_flags.h; do
  gh api "repos/pichenettes/stmlib/contents/$f?ref=$C" --jq .content | base64 -d > "src/stmlib/$f"; done
grep -L "Permission is hereby granted" src/stmlib/*.h src/stmlib/*/*.h src/tides2/*.h src/tides2/*.cc src/tides2/ramp/*.h
```
Open every file `grep -L` lists and confirm its licence. Stop and tell Tony if any is not MIT.

- [ ] **Step 3: Write the include and unity units**

`src/lumina/tides_include.hpp`:
```cpp
// TEST selects stmlib's portable code: no ARM-only asm and no ".ramtext" section.
#pragma once
#ifndef TEST
#define TEST
#endif
#ifndef _USE_MATH_DEFINES
#define _USE_MATH_DEFINES
#endif
#include <algorithm>
#include <cmath>
#include "tides2/poly_slope_generator.h"
```
`src/vendor_tides.cpp`:
```cpp
// The only unit that compiles the vendored engine (Emilie Gillet, MIT). Vendored files stay unmodified.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-local-typedef"
#pragma GCC diagnostic ignored "-Wshadow"
#include "lumina/tides_include.hpp"
#include "tides2/resources.cc"
#include "tides2/poly_slope_generator.cc"
#pragma GCC diagnostic pop
```
- [ ] **Step 4: First test**, `tools/core_test.cpp`:
```cpp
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
```
`tools/test.sh`:
```bash
#!/usr/bin/env bash
set -e
cd "$(dirname "$0")/.."
SDK="../mpc-plugin-builder-sdk"; ZIGPY="$SDK/.sdk-tools/zigenv/Scripts/python.exe"
mkdir -p build
"$ZIGPY" -m ziglang c++ -std=c++17 -O2 -Wall -Wextra -target x86_64-windows-gnu -Isrc tools/core_test.cpp src/vendor_tides.cpp -o build/core_test.exe
./build/core_test.exe
```
Also create `.gitattributes` containing `*.sh text eol=lf`.

- [ ] **Step 5:** Run `bash tools/test.sh`. Expected: `ALL PASSED`, no warnings. If a vendored header warns from `core_test.cpp`, add the same diagnostic pragmas around the include in `tides_include.hpp`.
- [ ] **Step 6:** Write `THIRD_PARTY_NOTICES.md`: Tides 2 (github.com/pichenettes/eurorack) and stmlib (commit above), © Émilie Gillet, the full MIT text copied from `poly_slope_generator.h`, the MIT text from the SDK `LICENSE`, and: "SYZYGY is an independent project, not affiliated with or endorsed by Émilie Gillet or Mutable Instruments." Commit.

---

### Task 2: The core, and pitch in tune

**Files:** Create `src/lumina/syzygy_core.hpp`; modify `tools/core_test.cpp`.
**Interfaces:** Produces `syz::Settings`, `syz::Transport`, `syz::Core` with `prepare(double)`, `reset()`, `setSettings(const Settings&)`, `setTransport(const Transport&)`, `noteOn(int,float)`, `noteOff(int)`, `allNotesOff()`, `sustain(bool)`, `pitchBend(float semitones)`, `process(float* L, float* R, int n)`, `activeVoices() const`.

- [ ] **Step 1: Failing pitch test** (add `#include "lumina/syzygy_core.hpp"`, call `testPitch()` from `main`):
```cpp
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
```
- [ ] **Step 2:** Run `bash tools/test.sh`. Expected: compile error, `syzygy_core.hpp` not found.
- [ ] **Step 3: Write `src/lumina/syzygy_core.hpp`:**
```cpp
// SYZYGY core. Per voice: 4 related waves -> panned to stereo -> low-pass -> ADSR.
// All voices summed -> DC block -> chorus -> reverb -> level -> soft limit.
#pragma once
#include <cstdint>
#include <vector>
#include "lumina/tides_include.hpp"

namespace syz {

constexpr int kVoices = 8, kChunk = 16;
enum Relation { Phase = 0, Ratio = 1, Orbit = 2 };

struct Settings {                       // plain units; percentages are 0..1
  float level = 0.8f;
  int relation = Phase;
  float shape = 0.5f, slope = 0.5f, smooth = 0.5f, shift = 0.65f, spread = 0.7f;
  float coarse = 0, fine = 0, glide = 0;                      // semitones, cents, seconds
  float cutoff = 8000, resonance = 0.15f, filterEnv = 0.2f, keyTrack = 0.3f;
  float attack = 0.01f, decay = 0.4f, sustainLevel = 0.8f, release = 0.4f, velocity = 0.6f;
  float moonDepth = 0.3f, moonRate = 0.1f; int moonSync = 0; float moonVoice = 0.25f;
  float chorus = 0.3f, reverbMix = 0.2f, reverbSize = 0.6f;
};
struct Transport { bool playing = false, ppqValid = false; double ppq = 0, bpm = 120; };

// Quarter notes per Moon cycle for moonSync 1..7 (0 = free, in Hz).
inline double moonBeats(int sync) { static const double b[8] = {0, 1, 2, 4, 8, 16, 32, 64}; return b[sync < 0 ? 0 : (sync > 7 ? 7 : sync)]; }
inline float limit(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }

struct Adsr {
  enum Stage { Idle, Attack, Decay, Release } stage = Idle;
  float v = 0;
  float next(float a, float d, float s, float r) {
    if (stage == Attack) { v += a * (1.3f - v); if (v >= 1.0f) { v = 1.0f; stage = Decay; } }
    else if (stage == Decay) v += d * (s - v);
    else if (stage == Release) { v -= r * v; if (v < 1.0e-4f) { v = 0; stage = Idle; } }
    return v;
  }
};

struct Voice {
  tides::PolySlopeGenerator gen;
  Adsr env;
  int note = -1, pending = -1;
  float velocity = 1, pendingVelocity = 1, pitch = 69, fade = 1;
  bool held = false, sustained = false, stealing = false;
  uint32_t age = 0;
  float ic1l = 0, ic2l = 0, ic1r = 0, ic2r = 0;        // filter state
  bool active() const { return env.stage != Adsr::Idle || stealing; }
  void clearSound() { gen.Init(); ic1l = ic2l = ic1r = ic2r = 0; }
};

struct Line {                                          // preallocated delay line
  std::vector<float> d; int w = 0;
  void init(int n) { d.assign((size_t)n, 0.0f); w = 0; }
  void clear() { for (float& x : d) x = 0; w = 0; }
  void push(float x) { d[(size_t)w] = x; if (++w >= (int)d.size()) w = 0; }
  float read(float back) const {
    const int n = (int)d.size(); float p = (float)w - back; while (p < 0) p += (float)n;
    const int i = (int)p; const float f = p - (float)i;
    const float a = d[(size_t)(i % n)];
    return a + f * (d[(size_t)((i + 1) % n)] - a);
  }
};

class Core {
 public:
  void prepare(double sr) {
    sr_ = (float)sr;
    chorus_[0].init((int)(0.05 * sr)); chorus_[1].init((int)(0.05 * sr));
    static const int comb[8] = {1116, 1188, 1277, 1356, 1139, 1211, 1300, 1379};
    static const int ap[4] = {556, 441, 579, 464};
    for (int i = 0; i < 8; ++i) comb_[i].init((int)(comb[i] * sr / 44100.0));
    for (int i = 0; i < 4; ++i) ap_[i].init((int)(ap[i] * sr / 44100.0));
    reset();
  }
  void reset() {
    for (Voice& v : voice_) {
      v.clearSound(); v.env = Adsr(); v.note = v.pending = -1; v.fade = 1; v.pitch = 69;
      v.held = v.sustained = v.stealing = false; v.age = 0;
    }
    for (Line& l : chorus_) l.clear();
    for (Line& l : comb_) l.clear();
    for (Line& l : ap_) l.clear();
    for (float& x : damp_) x = 0;
    dcxl_ = dcyl_ = dcxr_ = dcyr_ = 0; clock_ = 0; moonPhase_ = ppqRun_ = 0; chorusPhase_ = 0;
    chorusDelay_ = 0.012f * sr_; level_ = s_.level; t_ = Transport();
    bend_ = 0; pedal_ = false; lastPitch_ = -1;
  }
  void setSettings(const Settings& s) { s_ = s; }
  void setTransport(const Transport& t) { t_ = t; if (t.playing && t.ppqValid) ppqRun_ = t.ppq; }

  void noteOn(int note, float velocity) {
    Voice* idle = nullptr; Voice* oldestRel = nullptr; Voice* oldest = nullptr;
    for (Voice& v : voice_) {
      if (!v.active()) { if (!idle) idle = &v; continue; }
      if (!v.held && (!oldestRel || v.age < oldestRel->age)) oldestRel = &v;
      if (!oldest || v.age < oldest->age) oldest = &v;
    }
    if (idle) { idle->clearSound(); start(*idle, note, velocity); return; }
    Voice& v = oldestRel ? *oldestRel : *oldest;       // fade out, then start
    v.stealing = true; v.pending = note; v.pendingVelocity = velocity; v.held = true; v.sustained = false; v.note = note; v.age = ++clock_;
  }
  void noteOff(int note) {
    for (Voice& v : voice_) if (v.held && v.note == note) {
      v.held = false;
      if (pedal_) v.sustained = true; else letGo(v);
    }
  }
  void sustain(bool down) {
    pedal_ = down;
    if (!down) for (Voice& v : voice_) if (v.sustained) { v.sustained = false; letGo(v); }
  }
  void allNotesOff() {
    pedal_ = false;
    for (Voice& v : voice_) if (v.active()) { v.held = v.sustained = false; letGo(v); }
  }
  void pitchBend(float semitones) { bend_ = semitones; }
  int activeVoices() const { int n = 0; for (const Voice& v : voice_) n += v.active() ? 1 : 0; return n; }

  void process(float* outL, float* outR, int n) {
    for (int done = 0; done < n; done += kChunk) chunk(outL + done, outR + done, std::min(kChunk, n - done));
  }

 private:
  void letGo(Voice& v) {
    if (v.stealing) { v.stealing = false; v.fade = 1; }
    v.env.stage = Adsr::Release;
  }
  void start(Voice& v, int note, float velocity) {
    v.note = note; v.velocity = velocity; v.held = true; v.sustained = false; v.stealing = false; v.fade = 1;
    v.pitch = (s_.glide > 0.001f && lastPitch_ >= 0) ? lastPitch_ : (float)note;
    lastPitch_ = (float)note; v.env.stage = Adsr::Attack; v.age = ++clock_;
  }
  float coef(float seconds) const { return 1.0f - std::exp(-1.0f / (std::max(seconds, 0.001f) * sr_ * 0.35f)); }

  void chunk(float* outL, float* outR, int n) {
    float mixL[kChunk] = {}, mixR[kChunk] = {};
    // Moon position: locked to the host while it plays, otherwise free running.
    const double beats = moonBeats(s_.moonSync);
    const double step = (double)n / sr_ * (t_.bpm / 60.0);
    if (beats > 0) {
      if (t_.playing && t_.ppqValid) moonPhase_ = ppqRun_ / beats;
      else moonPhase_ += step / beats;
    } else moonPhase_ += (double)s_.moonRate * n / sr_;
    ppqRun_ += step;
    moonPhase_ -= std::floor(moonPhase_);

    const float ca = coef(s_.attack), cd = coef(s_.decay), cr = coef(s_.release);
    const float glide = s_.glide > 0.001f ? 1.0f - std::exp(-(float)n / (s_.glide * sr_ * 0.35f)) : 1.0f;
    static const float basePan[4] = {-1.0f, 0.33f, -0.33f, 1.0f};
    stmlib::GateFlags gate[kChunk] = {};
    tides::PolySlopeGenerator::OutputSample wave[kChunk];

    for (int vi = 0; vi < kVoices; ++vi) {
      Voice& v = voice_[vi];
      if (!v.active()) continue;
      v.pitch += glide * ((float)v.note - v.pitch);
      const float semis = v.pitch + bend_ + s_.coarse + s_.fine * 0.01f;
      const float hz = 440.0f * std::pow(2.0f, (semis - 69.0f) / 12.0f);
      const float moon = s_.moonDepth * (float)std::sin(2.0 * M_PI * (moonPhase_ + (double)s_.moonVoice * vi / kVoices));

      float shift = s_.shift, width = s_.spread, panShift = 0;
      tides::OutputMode mode = tides::OUTPUT_MODE_SLOPE_PHASE;
      if (s_.relation == Ratio) { mode = tides::OUTPUT_MODE_FREQUENCY; panShift = 0.5f * moon; }
      else {
        shift = limit(s_.shift + 0.35f * moon, 0.0f, 1.0f);
        width = limit(s_.spread * (1.0f + 0.5f * moon), 0.0f, 1.0f);
        if (s_.relation == Orbit) {
          // The engine's position index is |2*shift-1|*5.1 over channels 1..4, and 0 is silent. Map to 1..4.
          mode = tides::OUTPUT_MODE_AMPLITUDE;
          shift = 0.5f + 0.5f * (1.0f + 3.0f * shift) / 5.1f;
        }
      }
      v.gen.Render(tides::RAMP_MODE_LOOPING, mode, tides::RANGE_AUDIO, limit(hz / sr_, 0.00001f, 0.25f),
                   limit(s_.slope, 0.0f, 1.0f), limit(s_.shape, 0.0f, 1.0f), limit(s_.smooth, 0.0f, 1.0f),
                   shift, gate, nullptr, wave, (size_t)n);

      float gl[4], gr[4];
      const float norm = s_.relation == Orbit ? 1.0f : 0.5f;
      for (int c = 0; c < 4; ++c) {
        const float pan = limit(basePan[c] * width + panShift, -1.0f, 1.0f);
        const float a = (pan + 1.0f) * 0.25f * (float)M_PI;
        gl[c] = std::cos(a) * norm * 0.2f; gr[c] = std::sin(a) * norm * 0.2f;   // 0.2: engine is about +/-5
      }
      // Zero-delay-feedback low-pass, coefficients once per chunk.
      const float octaves = s_.filterEnv * 6.0f * v.env.v + s_.keyTrack * (semis - 60.0f) / 12.0f;
      const float fc = limit(s_.cutoff * std::pow(2.0f, octaves), 20.0f, 0.45f * sr_);
      const float g = std::tan((float)M_PI * fc / sr_), k = 2.0f - 1.9f * s_.resonance;
      const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
      const float vel = (1.0f - s_.velocity) + s_.velocity * v.velocity;
      auto lp = [&](float x, float& ic1, float& ic2) {
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2; return v2;
      };
      for (int i = 0; i < n; ++i) {
        float l = 0, r = 0;
        for (int c = 0; c < 4; ++c) { l += wave[i].channel[c] * gl[c]; r += wave[i].channel[c] * gr[c]; }
        const float amp = v.env.next(ca, cd, s_.sustainLevel, cr) * vel * v.fade * 0.35f;
        mixL[i] += lp(l, v.ic1l, v.ic2l) * amp; mixR[i] += lp(r, v.ic1r, v.ic2r) * amp;
        if (v.stealing && v.fade > 0) v.fade = std::max(0.0f, v.fade - 1.0f / 96.0f);
      }
      if (v.stealing && v.fade <= 0) {
        const bool stillHeld = v.held, sus = v.sustained;
        v.clearSound(); v.env = Adsr();
        start(v, v.pending, v.pendingVelocity); v.held = stillHeld; v.sustained = sus;
      }
    }
    effects(mixL, mixR, outL, outR, n);
  }

  void effects(const float* inL, const float* inR, float* outL, float* outR, int n) {
    chorusPhase_ += 0.6f * n / sr_; if (chorusPhase_ >= 1) chorusPhase_ -= 1;
    const float target = 0.012f * sr_ + 0.004f * sr_ * std::sin(2.0f * (float)M_PI * chorusPhase_);
    const float step = (target - chorusDelay_) / (float)n;
    const float fb = 0.70f + 0.28f * s_.reverbSize;
    for (int i = 0; i < n; ++i) {
      const float l = inL[i] - dcxl_ + 0.9992f * dcyl_; dcxl_ = inL[i]; dcyl_ = l;
      const float r = inR[i] - dcxr_ + 0.9992f * dcyr_; dcxr_ = inR[i]; dcyr_ = r;
      chorusDelay_ += step;
      chorus_[0].push(l); chorus_[1].push(r);
      const float cl = l + s_.chorus * 0.7f * chorus_[0].read(chorusDelay_);
      const float cr = r + s_.chorus * 0.7f * chorus_[1].read(0.024f * sr_ - chorusDelay_);
      const float send = (cl + cr) * 0.12f;
      float wet[2] = {0, 0};
      for (int c = 0; c < 8; ++c) {
        const float y = comb_[c].read((float)comb_[c].d.size() - 1);
        damp_[c] += 0.6f * (y - damp_[c]); comb_[c].push(send + damp_[c] * fb); wet[c / 4] += y;
      }
      for (int a = 0; a < 4; ++a) {
        float& x = wet[a / 2]; const float y = ap_[a].read((float)ap_[a].d.size() - 1);
        ap_[a].push(x + y * 0.5f); x = y - x * 0.5f;
      }
      level_ += 0.002f * (s_.level - level_);
      outL[i] = soft((cl + s_.reverbMix * wet[0]) * level_);
      outR[i] = soft((cr + s_.reverbMix * wet[1]) * level_);
    }
  }
  static float soft(float x) {                         // linear below 0.8, never beyond 1.0
    const float a = std::fabs(x); if (a <= 0.8f) return x;
    const float y = 0.8f + 0.2f * (a - 0.8f) / (a - 0.6f);
    return x < 0 ? -y : y;
  }

  Voice voice_[kVoices];
  Settings s_; Transport t_;
  Line chorus_[2], comb_[8], ap_[4];
  float damp_[8] = {};
  float sr_ = 44100, dcxl_ = 0, dcyl_ = 0, dcxr_ = 0, dcyr_ = 0, chorusPhase_ = 0, chorusDelay_ = 529, level_ = 0.8f, bend_ = 0, lastPitch_ = -1;
  double moonPhase_ = 0, ppqRun_ = 0;
  uint32_t clock_ = 0;
  bool pedal_ = false;
};

}  // namespace syz
```
- [ ] **Step 4:** Run `bash tools/test.sh`. Expected `ALL PASSED`. If a pitch check fails, print the strongest partial and use superpowers:systematic-debugging; do not widen the 2-cent limit.
- [ ] **Step 5:** Commit.

---

### Task 3: Voice behaviour and safety

**Files:** Modify `tools/core_test.cpp`; change `syzygy_core.hpp` only where a test fails.

- [ ] **Step 1: Add tests and call each from `main`**
```cpp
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
```
- [ ] **Step 2:** Run. Expected `ALL PASSED`. For any failure use superpowers:systematic-debugging. Commit.

---

### Task 4: Relations and Moon

**Files:** Modify `tools/core_test.cpp`.

- [ ] **Step 1: Add tests and call each from `main`**
```cpp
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
```
- [ ] **Step 2:** Run; expected `ALL PASSED`. Commit.

---

### Task 5: Wrapper, identity and SDK host test

**Files:** Create `src/Syzygy.cpp`, `src/lumina/programs.hpp`, `plugin.json`, `LICENSE` (MIT, "2026 Lumina Aerospace LLC"), `README.md`.
**Interfaces:** `programs.hpp` produces `syz::kNumPrograms`, `syz::FactoryProgram { const char* name; float v[26]; }`, `syz::kPrograms[]`; values are in parameter order and on-screen units.

- [ ] **Step 1: `plugin.json`**
```json
{
  "name": "SYZYGY",
  "manufacturer": "Lumina Aerospace LLC",
  "version": "0.1.0",
  "format": "vst2",
  "kind": "instrument",
  "uid": "SyZg",
  "numInputs": 0,
  "numOutputs": 2,
  "category": "Synth",
  "file32": "VST/syzygy-arm32.so",
  "file64": "VST/syzygy-arm64.so",
  "description": "SYZYGY: eight-voice instrument. Every note is four related waves spread across stereo, in phase, ratio or orbit relation, with a tempo-synced Moon cycle, filter, chorus and reverb. Lumina Aerospace LLC.",
  "author": "Lumina Aerospace LLC",
  "url": "https://github.com/Luminous-Works/mpc-vst-syzygy",
  "license": "MIT"
}
```
- [ ] **Step 2: `src/lumina/programs.hpp`.** Starting values; Tony tunes by ear in Task 8.
```cpp
#pragma once
namespace syz {
struct FactoryProgram { const char* name; float v[26]; };
// Level, Relation, Shape, Slope, Smooth, Shift, Spread, Coarse, Fine, Glide, Cutoff, Reso, FiltEnv, KeyTrk,
// A, D, S, R, Vel, MoonDepth, MoonRate, MoonSync, MoonVoice, Chorus, RevMix, RevSize
static const FactoryProgram kPrograms[] = {
 {"First Light",  {80,0,50,50,50,65,70,0,0,0,      8000,15,20,30, 0.01f,0.4f,80,0.4f,60,   30,0.1f,0,25,  30,20,60}},
 {"Neap Pad",     {78,0,40,50,42,72,90,0,0,0,      3500,10,10,30, 0.9f,1.5f,85,2.5f,40,    60,0.1f,4,50,  55,40,80}},
 {"Spring Pad",   {76,0,62,45,55,80,100,0,0,0,     5200,20,15,40, 0.6f,1.2f,80,1.8f,40,    70,0.1f,5,60,  50,35,75}},
 {"Undertow",     {82,0,30,70,35,58,40,-12,0,0,    900,35,45,50,  0.005f,0.5f,60,0.2f,60,  20,0.2f,3,0,   10,8,40}},
 {"Foam Lead",    {76,0,70,35,62,60,50,0,0,0.08f,  7000,25,25,40, 0.005f,0.3f,75,0.25f,50, 25,4.0f,0,0,   30,22,55}},
 {"Glass Reef",   {74,0,85,50,50,90,85,0,0,0,      11000,5,10,40, 0.002f,0.9f,0,0.9f,80,   40,0.3f,0,40,  35,35,70}},
 {"Slack Water",  {78,0,20,50,30,68,80,0,0,0,      2400,10,0,20,  1.5f,2.0f,90,3.5f,30,    45,0.05f,6,70, 45,45,90}},
 {"Rip Brass",    {78,0,60,25,58,56,60,0,0,0.02f,  1800,20,60,40, 0.04f,0.6f,65,0.3f,70,   15,0.2f,0,10,  25,18,50}},
 {"Octave Moon",  {76,1,50,50,45,88,70,0,0,0,      6000,10,20,30, 0.02f,0.8f,70,0.6f,60,   60,0.2f,3,50,  30,30,65}},
 {"Sub Stack",    {80,1,45,50,45,2,30,0,0,0,       1400,25,35,50, 0.005f,0.4f,70,0.25f,60, 20,0.1f,0,0,   15,8,40}},
 {"Fifths Ashore",{74,1,55,50,48,79,85,0,0,0,      4200,15,25,30, 0.3f,1.0f,75,1.4f,50,    55,0.1f,4,60,  45,38,75}},
 {"Beating Deep", {76,1,40,50,45,45,90,0,0,0,      3000,10,10,30, 0.8f,1.5f,85,2.0f,40,    50,0.07f,0,80, 35,35,80}},
 {"Chord Buoy",   {72,1,50,50,40,69,80,0,0,0,      3800,20,35,30, 0.005f,0.7f,20,0.5f,70,  40,0.5f,2,30,  30,28,60}},
 {"Harbor Organ", {72,1,25,50,50,88,60,0,0,0,      9000,5,0,10,   0.005f,0.1f,100,0.12f,20,35,5.5f,0,0,   55,25,50}},
 {"Bell Marker",  {70,1,15,50,50,98,75,12,0,0,     10000,5,15,40, 0.002f,1.6f,0,1.8f,85,   30,0.2f,0,40,  20,40,75}},
 {"Wide Cluster", {70,1,65,50,38,31,100,0,0,0,     2600,25,20,30, 1.2f,2.0f,80,3.0f,30,    80,0.1f,5,75,  50,50,90}},
 {"Slow Orbit",   {78,2,50,50,50,50,100,0,0,0,     6000,15,15,30, 0.4f,1.0f,80,1.2f,50,    90,0.1f,4,25,  30,30,70}},
 {"Satellite",    {76,2,70,40,55,35,90,0,0,0,      7500,30,25,40, 0.005f,0.3f,50,0.3f,60,  85,0.1f,2,50,  25,22,55}},
 {"Perigee Bass", {82,2,35,65,40,10,35,-12,0,0,    1100,30,50,50, 0.005f,0.35f,55,0.18f,70,30,0.1f,3,0,   8,5,35}},
 {"Apogee Keys",  {76,2,55,50,52,60,70,0,0,0,      5000,15,35,40, 0.003f,0.8f,25,0.5f,75,  50,0.1f,1,30,  35,25,60}},
 {"Eclipse",      {74,2,80,30,70,75,95,0,0,0,      3200,35,30,30, 1.0f,1.5f,75,2.2f,40,    100,0.1f,6,50, 45,45,85}},
 {"Gibbous",      {76,2,45,60,45,45,80,0,0,0.15f,  4500,20,20,40, 0.02f,0.6f,70,0.5f,50,   70,0.1f,3,15,  40,25,60}},
 {"Pulse Tide",   {74,2,95,50,60,50,100,0,0,0,     8000,25,15,40, 0.002f,0.2f,60,0.15f,60, 100,0.1f,1,12, 20,20,50}},
 {"Night Swim",   {76,2,20,50,35,65,100,0,0,0,     2200,10,10,20, 1.4f,2.0f,90,3.2f,30,    75,0.05f,7,80, 55,48,92}},
};
constexpr int kNumPrograms = (int)(sizeof(kPrograms) / sizeof(kPrograms[0]));
static_assert(kNumPrograms == 24, "spec asks for about 24 programs");
}  // namespace syz
```
- [ ] **Step 3: `src/Syzygy.cpp`**
```cpp
// SYZYGY, an MPC instrument by Lumina Aerospace LLC. Wrapper only; the sound is in lumina/syzygy_core.hpp.
// Parameter ids and order are permanent. Append only. Parameter 0 is Level (the host nudges it on load).
#include "mpc_plugin.h"
#include "lumina/syzygy_core.hpp"
#include "lumina/programs.hpp"

namespace {
enum P { Level, Rel, Shape, Slope, Smooth, Shift, Spread, Coarse, Fine, Glide, Cutoff, Reso, FEnv, KTrk,
         Att, Dec, Sus, Rls, Vel, MDepth, MRate, MSync, MVoice, Chorus, RMix, RSize, kCount };
static_assert(kCount == 26, "keep in step with programs.hpp");
}

class Syzygy : public mpc::Plugin {
 public:
  Syzygy() : mpc::Plugin(makeInfo()) {
    auto pct = [this](const char* id, const char* name, float def) { addParam(mpc::floatParam(id, name, 0, 100, def, "%", 0)); };
    auto secs = [this](const char* id, const char* name, float def) { addParam(mpc::logParam(id, name, 0.002f, 8.0f, def, "s", 2)); };
    pct("level", "Level", 80);
    addParam(mpc::choiceParam("relation", "Relation", {"Phase", "Ratio", "Orbit"}, 0));
    pct("shape", "Shape", 50); pct("slope", "Slope", 50); pct("smooth", "Smooth", 50); pct("shift", "Shift", 65); pct("spread", "Spread", 70);
    addParam(mpc::intParam("coarse", "Coarse", -24, 24, 0, "st"));
    addParam(mpc::floatParam("fine", "Fine", -50, 50, 0, "ct", 0));
    addParam(mpc::floatParam("glide", "Glide", 0, 2, 0, "s", 2));
    addParam(mpc::logParam("cutoff", "Cutoff", 20, 18000, 8000, "Hz", 0));
    pct("resonance", "Resonance", 15); pct("filterenv", "Filter Env", 20); pct("keytrack", "Key Track", 30);
    secs("attack", "Attack", 0.01f); secs("decay", "Decay", 0.4f); pct("sustain", "Sustain", 80); secs("release", "Release", 0.4f);
    pct("velocity", "Velocity", 60); pct("moondepth", "Moon Depth", 30);
    addParam(mpc::logParam("moonrate", "Moon Rate", 0.01f, 10.0f, 0.1f, "Hz", 2));
    addParam(mpc::choiceParam("moonsync", "Moon Sync", {"Free", "1/4", "1/2", "1 bar", "2 bars", "4 bars", "8 bars", "16 bars"}, 0));
    pct("moonvoice", "Moon Voice", 25); pct("chorus", "Chorus", 30); pct("reverbmix", "Reverb Mix", 20); pct("reverbsize", "Reverb Size", 60);
    for (const syz::FactoryProgram& p : syz::kPrograms) addProgram(p.name, std::vector<float>(p.v, p.v + kCount));
  }
  void prepare(double sampleRate, int) override { core_.prepare(sampleRate); }
  void reset() override { core_.reset(); }
  void process(mpc::ProcessContext& ctx) override {
    auto pc = [this](int i) { return get(i) * 0.01f; };
    syz::Settings s;
    s.level = pc(Level); s.relation = getInt(Rel); s.shape = pc(Shape); s.slope = pc(Slope); s.smooth = pc(Smooth); s.shift = pc(Shift); s.spread = pc(Spread);
    s.coarse = (float)getInt(Coarse); s.fine = get(Fine); s.glide = get(Glide); s.cutoff = get(Cutoff); s.resonance = pc(Reso); s.filterEnv = pc(FEnv); s.keyTrack = pc(KTrk);
    s.attack = get(Att); s.decay = get(Dec); s.sustainLevel = pc(Sus); s.release = get(Rls); s.velocity = pc(Vel);
    s.moonDepth = pc(MDepth); s.moonRate = get(MRate); s.moonSync = getInt(MSync); s.moonVoice = pc(MVoice);
    s.chorus = pc(Chorus); s.reverbMix = pc(RMix); s.reverbSize = pc(RSize);
    core_.setSettings(s);
    syz::Transport t;
    t.playing = ctx.transport.playing; t.ppqValid = ctx.transport.ppqValid; t.ppq = ctx.transport.ppqPos;
    if (ctx.transport.tempoValid) t.bpm = ctx.transport.bpm;
    core_.setTransport(t);
    float* l = ctx.outputs[0];
    float* r = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
    int frame = 0, mi = 0;                      // split at MIDI offsets for sample-accurate notes
    while (frame < ctx.numFrames) {
      while (mi < ctx.numMidiEvents && ctx.midi[mi].sampleOffset <= frame) midi(ctx.midi[mi++]);
      int end = ctx.numFrames;
      if (mi < ctx.numMidiEvents) end = mpc::clamp(ctx.midi[mi].sampleOffset, frame + 1, ctx.numFrames);
      core_.process(l + frame, r + frame, end - frame);   // the core advances its own beat clock
      frame = end;
    }
  }
 private:
  static mpc::PluginInfo makeInfo() {
    mpc::PluginInfo i;
    i.name = "SYZYGY"; i.vendor = "Lumina Aerospace LLC"; i.uniqueId = MPC_FOURCC('S', 'y', 'Z', 'g');
    i.version = 100; i.isInstrument = true; i.numInputs = 0; i.numOutputs = 2;
    return i;
  }
  void midi(const mpc::MidiEvent& e) {
    if (e.isNoteOn()) core_.noteOn(e.note(), e.velocity() / 127.0f);
    else if (e.isNoteOff()) core_.noteOff(e.note());
    else if (e.isAllNotesOff()) core_.allNotesOff();
    else if (e.isPitchBend()) core_.pitchBend(e.pitchBend() / 8192.0f * 2.0f);
    else if (e.isController() && e.controller() == 64) core_.sustain(e.controllerValue() >= 64);
  }
  syz::Core core_;
};

MPC_PLUGIN_ENTRY(Syzygy)
```
- [ ] **Step 4: `README.md`** with: what it is; the three relations and Moon; the controls; the build and test commands from this plan; "Built on the Tides 2 slope generator by Émilie Gillet (MIT)"; the independence statement; "Not tested on MPC hardware. CPU load on an MPC is unmeasured."; requirement MPC OS 3.10.1+ with external plugin support enabled (SDK AGENTS.md).
- [ ] **Step 5: Build and host test**
```bash
mkdir -p build
python "$SDK/tools/build.py" "$PWD" --no-ui 2>&1 | tee build/build.log
grep -i "warning" build/build.log
H="$SDK/.sdk-tools/host_sim.exe"
"$H" build/native/syzygy.dll test --notes 48,55,60,64 --wav build/test.wav
"$H" build/native/syzygy.dll test --playing --block 32 --seed 99
```
Expected: native, arm32 and arm64 all `ok`; no compiler warnings (UI notes from the SDK are fine at this stage); both reports without FAIL. Explain every WARN. Commit.

---

### Task 6: Measurements and preset renders

**Files:** Create `tools/measure.cpp`, `docs/MEASUREMENTS.md` (generated).

- [ ] **Step 1: `tools/measure.cpp`**
```cpp
#include "lumina/syzygy_core.hpp"
#include "lumina/programs.hpp"
#include <cstdio>
#include <string>
#include <vector>

static syz::Settings fromProgram(const float* v) {      // same scaling as Syzygy::process
  syz::Settings s; auto pc = [v](int i) { return v[i] * 0.01f; };
  s.level = pc(0); s.relation = (int)v[1]; s.shape = pc(2); s.slope = pc(3); s.smooth = pc(4); s.shift = pc(5); s.spread = pc(6);
  s.coarse = v[7]; s.fine = v[8]; s.glide = v[9]; s.cutoff = v[10]; s.resonance = pc(11); s.filterEnv = pc(12); s.keyTrack = pc(13);
  s.attack = v[14]; s.decay = v[15]; s.sustainLevel = pc(16); s.release = v[17]; s.velocity = pc(18);
  s.moonDepth = pc(19); s.moonRate = v[20]; s.moonSync = (int)v[21]; s.moonVoice = pc(22);
  s.chorus = pc(23); s.reverbMix = pc(24); s.reverbSize = pc(25);
  return s;
}
static void render(syz::Core& c, std::vector<float>& l, std::vector<float>& r, int n) {
  const size_t at = l.size(); l.resize(at + n); r.resize(at + n);
  for (int i = 0; i < n; i += 128) c.process(&l[at + i], &r[at + i], std::min(128, n - i));
}
static void wav(const std::string& path, const std::vector<float>& l, const std::vector<float>& r) {
  FILE* f = std::fopen(path.c_str(), "wb"); if (!f) { std::printf("cannot write %s\n", path.c_str()); return; }
  auto u32 = [f](uint32_t v) { std::fwrite(&v, 4, 1, f); }; auto u16 = [f](uint16_t v) { std::fwrite(&v, 2, 1, f); };
  const uint32_t bytes = (uint32_t)l.size() * 4;
  std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(1); u16(2); u32(44100); u32(176400); u16(4); u16(16);
  std::fwrite("data", 1, 4, f); u32(bytes);
  for (size_t i = 0; i < l.size(); ++i) { u16((uint16_t)(int16_t)(l[i] * 32767)); u16((uint16_t)(int16_t)(r[i] * 32767)); }
  std::fclose(f);
}
static double db(double power) { return 10.0 * std::log10(power + 1e-20); }

// Strongest component that is not a harmonic of f0, in dB below the strongest harmonic.
static double aliasDb(const std::vector<float>& x, double f0) {
  const int n = 32768, from = (int)x.size() - n; const double binHz = 44100.0 / n; double harm = 0, other = 0;
  for (int k = 4; k < n / 2; ++k) {
    double re = 0, im = 0;
    for (int i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos(2 * M_PI * i / (n - 1)), a = 2 * M_PI * (double)k * i / n; re += w * x[from + i] * std::cos(a); im += w * x[from + i] * std::sin(a); }
    const double hz = k * binHz, near = std::fabs(hz - f0 * std::floor(hz / f0 + 0.5));
    double& slot = (near <= 3 * binHz && hz > f0 * 0.5) ? harm : other;
    slot = std::max(slot, re * re + im * im);
  }
  return db(harm) - db(other);
}

int main() {
  static syz::Core c;
  std::printf("| # | Preset | stereo dB | mono dB | mono loss | peak |\n|---|---|---|---|---|---|\n");
  for (int p = 0; p < syz::kNumPrograms; ++p) {
    c.setSettings(fromProgram(syz::kPrograms[p].v)); c.prepare(44100);
    std::vector<float> l, r;
    for (int n : {48, 55, 64}) c.noteOn(n, 0.9f);
    render(c, l, r, 44100 * 4); c.allNotesOff(); render(c, l, r, 44100 * 2);
    double st = 0, mono = 0; float peak = 0;
    for (size_t i = 0; i < l.size(); ++i) { st += ((double)l[i] * l[i] + (double)r[i] * r[i]) / 2; const double m = (l[i] + r[i]) / 2.0; mono += m * m; peak = std::max(peak, std::max(std::fabs(l[i]), std::fabs(r[i]))); }
    st = db(st / l.size()); mono = db(mono / l.size());
    std::printf("| %d | %s | %.1f | %.1f | %.1f | %.3f |\n", p + 1, syz::kPrograms[p].name, st, mono, st - mono, peak);
    char name[128]; std::snprintf(name, sizeof name, "build/renders/%02d-%s.wav", p + 1, syz::kPrograms[p].name); wav(name, l, r);
  }
  std::printf("\n| Relation | note | strongest non-harmonic, dB below strongest harmonic |\n|---|---|---|\n");
  const char* names[3] = {"Phase", "Ratio", "Orbit"};
  for (int rel = 0; rel < 3; ++rel) for (int note : {93, 105}) {
    syz::Settings s; s.relation = rel; s.shape = 1; s.smooth = 1; s.shift = rel == syz::Ratio ? 18.5f / 21.0f : 0.5f;
    s.chorus = 0; s.reverbMix = 0; s.moonDepth = 0; s.cutoff = 18000; s.resonance = 0; s.filterEnv = 0;
    c.setSettings(s); c.prepare(44100); c.noteOn(note, 1);
    std::vector<float> l, r; render(c, l, r, 44100);
    std::printf("| %s | %d | %.1f |\n", names[rel], note, aliasDb(l, 440.0 * std::pow(2.0, (note - 69) / 12.0)));
  }
}
```
- [ ] **Step 2: Run**
```bash
mkdir -p build/renders
cxx tools/measure.cpp src/vendor_tides.cpp -o build/measure.exe && ./build/measure.exe | tee docs/MEASUREMENTS.md
```
- [ ] **Step 3:** Acceptance: every preset's mono loss ≤ 6 dB, peak < 1.0, stereo level between −30 and −10 dBFS. Adjust only that preset's Shift, Spread or Level (or `basePan` in the core if most Phase presets fail), then re-run all tests. Aliasing has no pass mark: record the numbers and state the worst case in README "Known gaps". Commit.

---

### Task 7: The midnight-sea screen

**Files:** Create `ui.json`, `tools/make_sea_skin.py`, `tools/skin_fix.py` (copy), `skins/` (generated).

- [ ] **Step 1: `ui.json`** (blocks of four for Q-Links):
```json
{ "kit": "amber", "pages": [
  { "name": "WAVES", "controls": [
    { "param": "Relation", "widget": "switch" }, { "param": "Shape", "widget": "knob" }, { "param": "Slope", "widget": "knob" }, { "param": "Smooth", "widget": "knob" },
    { "param": "Shift", "widget": "knob" }, { "param": "Spread", "widget": "knob" }, { "param": "Coarse", "widget": "knob", "polarity": "bipolar" }, { "param": "Fine", "widget": "knob", "polarity": "bipolar" },
    { "param": "Level", "widget": "fader" }, { "param": "Glide", "widget": "knob" }, "empty", "empty" ] },
  { "name": "MOON", "controls": [
    { "param": "Moon Depth", "widget": "knob" }, { "param": "Moon Rate", "widget": "knob" }, { "param": "Moon Sync", "widget": "slider", "overlay": "menu" }, { "param": "Moon Voice", "widget": "knob" },
    { "param": "Chorus", "widget": "knob" }, { "param": "Reverb Mix", "widget": "knob" }, { "param": "Reverb Size", "widget": "knob" }, "empty" ] },
  { "name": "SHORE", "controls": [
    { "param": "Cutoff", "widget": "knob" }, { "param": "Resonance", "widget": "knob" }, { "param": "Filter Env", "widget": "knob" }, { "param": "Key Track", "widget": "knob" },
    { "param": "Attack", "widget": "fader" }, { "param": "Decay", "widget": "fader" }, { "param": "Sustain", "widget": "fader" }, { "param": "Release", "widget": "fader" },
    { "param": "Velocity", "widget": "knob" }, "empty", "empty", "empty" ] }
] }
```
- [ ] **Step 2:** Run the full build (without `--no-ui`) so `build/params.json` is current.
- [ ] **Step 3: Start from Lumina's own Audity skin script**, which already handles frame order, menus and segment buttons:
```bash
A="../Audity '78/tools"; cp "$A/skin_fix.py" tools/skin_fix.py; cp "$A/make_blue_skin.py" tools/make_sea_skin.py
```
Edit `tools/make_sea_skin.py`:
1. Replace the module docstring with a description of the SYZYGY midnight-sea skin (original artwork).
2. Replace the colour constants and `TITLES` with:
```python
PLATE_TOP, PLATE_BOT = (9, 20, 34), (4, 10, 20)          # midnight sea
NAVY, NAVY_EDGE, NAVY_DK = (13, 31, 48), (30, 72, 92), (5, 14, 26)
CYAN = (46, 196, 182)                                     # teal accent (name kept: the helpers use it)
CORAL = (255, 107, 107)
SILVER_HI, SILVER_LO = (238, 240, 236), (168, 178, 180)
AMBER = CORAL
TITLES = {"WAVES": ["RELATION  ·  SHAPE", "SHIFT  ·  PITCH", "OUTPUT"], "MOON": ["MOON", "WATER"], "SHORE": ["FILTER", "ENVELOPE", "TOUCH"]}
```
3. In `knob_frame`, change the pointer line's fill to `CORAL + (255,)`; in `fader_frame`, change the cap's centre line fill to `CORAL + (255,)`.
4. Delete `WOOD_A`/`WOOD_B` and replace the whole `plate()` function with four static tide lines:
```python
def plate():
    w, h = 1280, 628
    img = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(img)
    for y in range(h):
        t = y / (h - 1)
        d.line((0, y, w, y), fill=tuple(int(PLATE_TOP[k] * (1 - t) + PLATE_BOT[k] * t) for k in range(3)))
    lines = Image.new("RGBA", (w * 2, h * 2), (0, 0, 0, 0))
    ld = ImageDraw.Draw(lines)
    for n, col in enumerate((CYAN, (32, 140, 150), (170, 90, 110), CORAL)):
        pts = [(x * 2, 2 * (540 + n * 18 + 22 * math.sin(2 * math.pi * x / 640 + n * math.pi / 4))) for x in range(0, w + 1, 4)]
        ld.line(pts, fill=col + (150,), width=4)
    img = img.convert("RGBA")
    img.alpha_composite(lines.resize((w, h), Image.LANCZOS))
    return img.convert("RGB")
```
5. In `page_background`, set `brand = "SYZYGY  ·  LUMINA AEROSPACE"` with fill `(120, 190, 190, 255)`, and the card title fill to `(120, 214, 205, 255)`.
6. In `main`, change the `sf.fix_menus` colour to `"ff2ec4b6"` and the final message to "sea skin written to".
- [ ] **Step 4: Generate, preview, check**
```bash
python "$SDK/tools/gen_ui.py" --params build/params.json --ui ui.json --out build/skin-stock --kit-cache build
python tools/make_sea_skin.py build/skin-stock skins
python "$SDK/tools/build.py" "$PWD"
python "$SDK/tools/ui_preview.py" --help
```
Render every page using the arguments the help shows (if the previewer rejects the `"empty"` strings, preview a temporary copy with `{"widget": "empty"}`). Open each PNG and check: no overlapping text, all controls readable, no card covering a control. `grep -riIl "mutable\|tides2\|\btides\b" skins ui.json plugin.json` must print nothing (the poetic name "Pulse Tide" lives in `programs.hpp` and is not the module name). Send the previews to Tony. Commit.

---

### Task 8: Tony's listen, package check, handoff

- [ ] **Step 1:** Send Tony the renders from Task 6 and the previews from Task 7. Ask whether the preset name "Pulse Tide" is too close to the module name. Apply the changes Tony asks for; re-run Tasks 3, 4 and 6 afterwards. **Stop here until Tony approves sound and look.**
- [ ] **Step 2: Final verification** (superpowers:verification-before-completion): `bash tools/test.sh`; a clean full build with 0 compiler warnings; both host_sim runs; `python "$SDK/tools/validate.py" "build/Lumina Aerospace LLC - VST - SYZYGY" --params build/params.json`.
- [ ] **Step 3: Package check:** `python "$SDK/tools/package.py" "$PWD"`. Confirm any shell scripts in the zip contain 0 carriage returns, and that LICENSE and notices are included (add them if the packager leaves them out). This is a local test package; catalog per-CPU zips are made later, only with Tony's go-ahead.
- [ ] **Step 4:** Write `docs/RELEASE-CHECKLIST.md`: GitHub repo; `tools/sdk_release.py` and `tools/catalog_check.py` from a catalog clone with `core.autocrlf=false`; publish the release as **not** a draft; catalog PR; device test; `tested.json`. Mark each as needing Tony. Commit.

## Spec coverage
Spec 2 → Task 1. Spec 3 and 4 → Tasks 2, 3. Spec 5 → Tasks 2, 4. Spec 6 → Tasks 2, 5, 6. Spec 7 → Tasks 1, 5, 7, 8. Spec 8 items: 1 → T5; 2 → T2, T4; 3 → T6; 4 → T6; 5 → T3; 6 → T3; 7 → T4; 8 → T5, T6. Spec 9 → T8.
Smoothing (spec 6): the engine interpolates its own parameters per block and Level is smoothed in `effects()`. Cutoff, resonance and pan step once per 16 samples; if zipper noise is audible in Task 8, add one-pole smoothing for those three in `chunk()`.
