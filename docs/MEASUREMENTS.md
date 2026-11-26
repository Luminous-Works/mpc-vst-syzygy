# SYZYGY measurements (PC render, 44.1 kHz; not MPC figures)

Each preset: notes 48, 55 and 64 held 4 s, then 2 s of release. Levels in dBFS, averaged over all 6 s.

| # | Preset | stereo dB | mono dB | mono loss | peak |
|---|---|---|---|---|---|
| 1 | First Light | -16.5 | -17.4 | 0.8 | 0.638 |
| 2 | Neap Pad | -14.3 | -15.3 | 1.0 | 0.922 |
| 3 | Spring Pad | -19.5 | -20.6 | 1.1 | 0.620 |
| 4 | Undertow | -17.4 | -17.4 | 0.0 | 0.660 |
| 5 | Foam Lead | -14.1 | -14.3 | 0.3 | 0.737 |
| 6 | Glass Reef | -35.3 | -37.1 | 1.8 | 0.290 |
| 7 | Slack Water | -21.7 | -23.7 | 2.0 | 0.323 |
| 8 | Rip Brass | -14.8 | -14.9 | 0.2 | 0.700 |
| 9 | Octave Moon | -18.8 | -19.7 | 0.9 | 0.867 |
| 10 | Sub Stack | -19.8 | -19.9 | 0.2 | 0.736 |
| 11 | Fifths Ashore | -17.1 | -18.9 | 1.8 | 0.759 |
| 12 | Beating Deep | -17.1 | -19.2 | 2.1 | 0.578 |
| 13 | Chord Buoy | -28.0 | -28.9 | 1.0 | 0.495 |
| 14 | Harbor Organ | -18.2 | -18.9 | 0.8 | 0.862 |
| 15 | Bell Marker | -29.6 | -31.1 | 1.5 | 0.678 |
| 16 | Wide Cluster | -12.9 | -15.9 | 3.0 | 0.914 |
| 17 | Slow Orbit | -14.5 | -15.0 | 0.4 | 0.705 |
| 18 | Satellite | -18.3 | -18.6 | 0.3 | 0.609 |
| 19 | Perigee Bass | -20.1 | -20.2 | 0.1 | 0.746 |
| 20 | Apogee Keys | -22.7 | -23.1 | 0.4 | 0.568 |
| 21 | Eclipse | -17.1 | -19.7 | 2.5 | 0.654 |
| 22 | Gibbous | -16.5 | -16.9 | 0.4 | 0.750 |
| 23 | Pulse Tide | -19.3 | -19.6 | 0.3 | 0.561 |
| 24 | Night Swim | -15.7 | -17.4 | 1.7 | 0.765 |

| Relation | note | strongest non-harmonic, dB below strongest harmonic |
|---|---|---|
| Phase | 93 | 42.2 |
| Phase | 105 | 40.3 |
| Ratio | 93 | 41.1 |
| Ratio | 105 | 12.7 |
| Orbit | 93 | 42.2 |
| Orbit | 105 | 40.3 |

## Result against the plan
- Mono loss: pass, all presets 6 dB or less (worst: Wide Cluster).
- Peak below 1.0: pass, all presets.
- Average level between -30 and -10 dBFS: **fail for Glass Reef and Bell Marker**, even at Level 100. Both have no sustain, so the 6 s average includes silence. Glass Reef's loudest 400 ms is also well below the other presets; this is a real balance gap for the listening pass.
- Aliasing: no pass mark. Worst case: Ratio relation, note 105, Shape and Smooth at maximum.
