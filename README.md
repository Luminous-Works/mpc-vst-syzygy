# SYZYGY

**Lumina Aerospace LLC.** An eight-voice instrument for Akai MPC standalone hardware. Every note is four related waves spread across stereo.

> **Not tested on MPC hardware.** CPU load on an MPC is unmeasured.

## Relations
| Relation | What Shift does |
|---|---|
| Phase | offsets the four waves in phase and direction |
| Ratio | picks one of 21 intervals and chords |
| Orbit | moves one wave through four stereo positions |

## Moon
One slow cycle, free-running in Hz or synced to the song (1/4 note to 16 bars). In Phase and Orbit it moves Shift and stereo width. In Ratio it moves stereo position only.

## Controls
Level, Relation, Shape, Slope, Smooth (low-pass below the middle, wavefold above), Shift, Spread, Coarse, Fine, Glide, Cutoff, Resonance, Filter Env, Key Track, Attack, Decay, Sustain, Release, Velocity, Moon Depth, Moon Rate, Moon Sync, Moon Voice, Chorus, Reverb Mix, Reverb Size. 24 factory programs, no samples.

## Requirements
MPC OS 3.10.1 or later with external plugin support enabled.

## Build and test
The MPC Plugin SDK must sit next to this folder.

    bash tools/test.sh
    python ../mpc-plugin-builder-sdk/tools/build.py "<this folder>"
    ../mpc-plugin-builder-sdk/.sdk-tools/host_sim build/native/syzygy.dll test --wav build/test.wav

## Credit
Built on the Tides 2 slope generator by Émilie Gillet (MIT). SYZYGY is an independent project, not affiliated with or endorsed by Émilie Gillet or Mutable Instruments. See THIRD_PARTY_NOTICES.md.
