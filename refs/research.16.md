## Piano Modelling & Acoustics Research Links

| Topic | Resource | Why It Matters |
|----------|----------|----------|
| Piano Soundboard Mobility | https://github.com/DatanoiseTV/epi/blob/main/docs/research/piano-soundboard-and-coupling.md | Excellent summary of measured bridge impedance, mobility, modal density, soundboard coupling, and published admittance measurements. Useful for modal soundboard design. [1](https://github.com/DatanoiseTV/epi/blob/main/docs/research/piano-soundboard-and-coupling.md) |
| Piano Physical Modelling Research | http://legacy.spa.aalto.fi/research/asp/piano/ | Aalto/TKK piano modelling research archive. Covers inharmonicity, sustain-pedal effects, beating, digital waveguides, and piano synthesis papers. [2](http://legacy.spa.aalto.fi/research/asp/piano/) |
| Soundboard Radiation Notes | https://github.com/mgth/unsampled-piano/blob/main/research_notes/piano_physical_synthesis/soundboard_radiation.md | Modern survey of bridge coupling, soundboard modelling, radiation, sympathetic resonance, and real-time physical modelling approaches. [3](https://github.com/mgth/unsampled-piano/blob/main/research_notes/piano_physical_synthesis/soundboard_radiation.md) |
| MAESSTRO Soundboard CAD Research | https://hal.science/hal-03235388v1/document | Describes physical simulation from hammer strike through radiated sound for virtual piano soundboard design. [4](https://hal.science/hal-03235388v1/document) |
| Acoustic Features of Piano Sounds | https://eprints.soton.ac.uk/id/eprint/333304/ | Thorough PhD thesis covering inharmonicity, coupled strings, double-decay behaviour, digital waveguides and piano acoustics analysis. [5](https://eprints.soton.ac.uk/id/eprint/333304/) |
| Piano Harmonic Analysis Dataset | https://pattern-logic-lab.com/datasets/piano-harmonic | Contains overtone amplitudes, harmonic decomposition, and inharmonicity coefficients derived from piano recordings. Useful for parameter fitting. [6](https://pattern-logic-lab.com/datasets/piano-harmonic) |

---

## Reference Recordings & Data Sets

| Resource | Contents | Use |
|----------|----------|----------|
| MAESTRO Dataset | Yamaha Disklavier recordings with aligned MIDI | Train optimisation agents, velocity curves, note-decay analysis |
| University of Iowa EMS Piano Samples | Individual piano notes recorded note-by-note | Extract inharmonicity, overtone balance, and decay behaviour. The harmonic-analysis dataset listed above is derived from these recordings. [6](https://pattern-logic-lab.com/datasets/piano-harmonic) |
| Salamander Grand Piano | Yamaha C5 sampled piano | Widely used by piano-modelling researchers for validation and comparison. [1](https://github.com/DatanoiseTV/epi/blob/main/docs/research/piano-soundboard-and-coupling.md) |
| Pianobook Libraries | Many commercial and vintage pianos | Comparative listening tests |
| Vienna Imperial | Bösendorfer Imperial recordings | Extended bass reference |
| Open Piano Competitions Recordings | Steinway, Fazioli, Yamaha concert grands | Compare brand characteristics |

---

## Most Relevant Papers By Subsystem

| Subsystem | Research Source |
|------------|------------|
| Hammer Model | Aalto/TKK Piano Research Archive [2](http://legacy.spa.aalto.fi/research/asp/piano/) |
| Inharmonicity | Rauhala et al., Fast Automatic Inharmonicity Estimation Algorithm (via Aalto archive) [2](http://legacy.spa.aalto.fi/research/asp/piano/) |
| Pedal Resonance | Analysis and Modeling of Piano Sustain-Pedal Effects (Aalto archive) [2](http://legacy.spa.aalto.fi/research/asp/piano/) |
| Beating & Coupled Strings | Acoustic Features of Piano Sounds thesis [5](https://eprints.soton.ac.uk/id/eprint/333304/) |
| Soundboard Modal Behaviour | Ege & Boutillon mobility research summaries [1](https://github.com/DatanoiseTV/epi/blob/main/docs/research/piano-soundboard-and-coupling.md)[3](https://github.com/mgth/unsampled-piano/blob/main/research_notes/piano_physical_synthesis/soundboard_radiation.md) |
| Radiation & Bridge Impedance | Unsampled Piano research notes [3](https://github.com/mgth/unsampled-piano/blob/main/research_notes/piano_physical_synthesis/soundboard_radiation.md) |
| Full Piano Physical Simulation | MAESSTRO project paper [4](https://hal.science/hal-03235388v1/document) |

---

## "Read These First" Priority Order

```text
1. Acoustic Features of Piano Sounds (Karatsovis)
2. TKK/Aalto Piano Modelling Collection
3. Ege & Boutillon Mobility Research
4. Unsampled Piano Research Notes
5. MAESSTRO Soundboard Paper
6. Iowa Piano Samples
7. MAESTRO Dataset
```

That reading list covers nearly every subsystem we've discussed:

```text
✓ Hammer felt physics
✓ Inharmonicity
✓ String coupling
✓ Bridge admittance
✓ Soundboard modes
✓ Radiation
✓ Pedal resonance
✓ Double decay
✓ Duplex scaling
✓ Physical piano synthesis
```

and is a solid foundation for a Pianoteq-class STK/Karplus piano engine.