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
