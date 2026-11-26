// SYZYGY core. Per voice: 4 related waves -> panned to stereo -> low-pass -> ADSR.
// All voices summed -> DC block -> chorus -> reverb -> level -> soft limit.
#pragma once
#include <cstdint>
#include <vector>
#include "lumina/tides_include.hpp"

namespace syz {

constexpr int kVoices = 8, kChunk = 16;
constexpr double kPi = 3.14159265358979323846;   // M_PI depends on include order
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
      const float moon = s_.moonDepth * (float)std::sin(2.0 * kPi * (moonPhase_ + (double)s_.moonVoice * vi / kVoices));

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
        const float a = (pan + 1.0f) * 0.25f * (float)kPi;
        gl[c] = std::cos(a) * norm * 0.2f; gr[c] = std::sin(a) * norm * 0.2f;   // 0.2: engine is about +/-5
      }
      // Zero-delay-feedback low-pass, coefficients once per chunk.
      const float octaves = s_.filterEnv * 6.0f * v.env.v + s_.keyTrack * (semis - 60.0f) / 12.0f;
      const float fc = limit(s_.cutoff * std::pow(2.0f, octaves), 20.0f, 0.45f * sr_);
      const float g = std::tan((float)kPi * fc / sr_), k = 2.0f - 1.9f * s_.resonance;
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
    const float target = 0.012f * sr_ + 0.004f * sr_ * std::sin(2.0f * (float)kPi * chorusPhase_);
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
