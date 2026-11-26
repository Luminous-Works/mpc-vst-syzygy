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
    for (int i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos(2 * syz::kPi * i / (n - 1)), a = 2 * syz::kPi * (double)k * i / n; re += w * x[from + i] * std::cos(a); im += w * x[from + i] * std::sin(a); }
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
