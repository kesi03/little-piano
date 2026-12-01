| Piano Model | Hammer Hardness | Inharmonicity | Detune (cents) | Board Brightness | Board Q | Duplex/Aliquot | Resonance | Modal Fingerprint | Hammer Character | Bridge Coupling |
|------------|------------|------------|------------|------------|------------|------------|------------|------------|------------|------------|
| Steinway D Hamburg | Medium-hard | Balanced | 0.35 | Neutral | Medium | Moderate | Strong | Even modal spacing | Warm concert grand | Balanced |
| Steinway D New York | Harder | Slightly higher | 0.40 | Bright | Medium | Strong | Strong | Brighter upper modes | More attack | Treble-enhanced |
| Steinway B | Medium | Medium | 0.30 | Slightly warm | Medium-high | Moderate | Strong | Dense low-mid modes | Singing tone | Balanced |
| Steinway O | Medium-soft | Medium-low | 0.25 | Warm | High | Moderate | Strong | Small-board emphasis | Intimate | Mid-focused |
| Bosendorfer 290 | Soft | Low | 0.20 | Dark | Very high | Moderate | Very high | Dense bass modes | Thick felt | Bass-heavy |
| Bosendorfer 225 | Soft | Low | 0.22 | Dark | High | Moderate | High | Similar to 290, less extreme | Warm | Bass-heavy |
| Yamaha CFX | Hard | High | 0.45 | Bright | Medium | Strong | Medium | Smooth concert spectrum | Fast attack | Treble-focused |
| Yamaha C7 | Very hard | High | 0.50 | Very bright | Medium-low | Strong | Medium | Dense upper modes | Aggressive | Treble-heavy |
| Yamaha S6X | Hard | Medium-high | 0.40 | Bright | Medium | Strong | Medium | Smooth upper register | Refined attack | Balanced-bright |
| Yamaha U3 | Hard | Medium-high | 0.50 | Bright | Low | Weak | Medium | Upright modal density | Percussive | Localized |
| Fazioli F308 | Hard | Medium-high | 0.30 | Clear | High | Very strong | High | Uniform modal spacing | Fast yet warm | Uniform |
| Fazioli F278 | Hard | Medium | 0.28 | Clear | High | Very strong | High | Smooth radiation | Refined | Uniform |
| Bechstein D282 | Medium-hard | Medium | 0.22 | Transparent | High | Strong | Medium | Detailed mids | Colourful felt | Mid-rich |
| Bechstein C234 | Medium | Medium | 0.20 | Warm-clear | High | Strong | Medium | Dense vocal-range modes | Lyrical | Mid-focused |
| Blüthner Model 1 | Medium-soft | Low | 0.25 | Warm | Very high | Very strong aliquot | High | Clustered upper modes | Singing felt | Broad coupling |
| Mason & Hamlin CC | Medium | Medium | 0.35 | Warm | Very high | Moderate | High | Strong low-mid modes | Powerful | Bass-mid emphasis |
| Kawai SK-EX | Medium | Medium | 0.30 | Dark-neutral | High | Strong | High | Smooth modal layout | Refined | Balanced |
| Baldwin SD10 | Medium-hard | Medium | 0.35 | Neutral | High | Moderate | High | American-style low-end | Powerful attack | Bass-weighted |
| Petrof P284 | Soft | Low | 0.25 | Dark | Very high | Moderate | High | Dense lower modal field | Soft felt | Warm coupling |
| Grotrian Concert Royal | Medium | Medium | 0.30 | Neutral | High | Strong | High | Rich modal sustain | Singing hammer | Balanced |

---

## Common DSP Architecture For All 20

```text
Hammer
 ├─ Nonlinear felt compression
 ├─ Velocity-dependent stiffness
 ├─ Velocity-dependent exponent
 ├─ Hysteresis
 ├─ Felt recovery memory
 ├─ Wear modelling
 └─ Contact-width filtering

        ↓

3 Coupled Strings
 ├─ Note-specific inharmonicity
 ├─ Longitudinal modes
 ├─ Partial-specific decay
 └─ Beating interaction

        ↓

Bridge
 ├─ Position-dependent coupling
 ├─ Velocity-dependent coupling
 └─ Note-dependent mode excitation

        ↓

50-Mode Soundboard
 ├─ Modal frequencies
 ├─ Mode-specific Q
 ├─ Mode-specific gain
 ├─ Radiation efficiency
 └─ Stereo positioning

        ↓

Duplex / Aliquot Layer

        ↓

Pedal Resonance Matrix

        ↓

Rim / Cabinet Resonances

        ↓

Output Radiation EQ
```

---

## Current Hammer Model Features

```text
✓ Nonlinear felt compression

F = k * x^p

✓ Velocity dependent stiffness

k(v)

✓ Velocity dependent exponent

p(v)

✓ Hysteresis

Loading force > release force

✓ Felt memory

compression history

✓ Contact damping

compression-dependent loss

✓ Hammer wear

aged vs fresh felt

✓ Contact width filtering

partial-dependent excitation

✓ Stable force law

bounded stiffness
bounded exponent
positive force
energy-dissipative damping
```

---

## Current Soundboard Features

```text
✓ 50 modal resonators

✓ Per-mode:
    frequency
    gain
    Q
    bridge coupling
    radiation

✓ Note-dependent excitation

A0 excites bass modes
C4 excites central modes
C8 excites treble modes

✓ Velocity-dependent modal excitation

pp  -> low modes
mf  -> low + mid
ff  -> low + mid + high
```

---

## Biggest Remaining Upgrades

```text
1. Full three-string energy exchange matrix

2. Dynamic bridge mobility model
   admittance(f)

3. Longitudinal string waveguide

4. Duplex scaling resonator network

5. Pedal resonance matrix (88x88 sparse)

6. Aliquot resonance for Blüthner

7. Soundboard radiation directivity

8. Action/key-off noises

9. Hammer shank flexibility

10. Multi-point hammer contact
```

If your goal is **Pianoteq-level realism with a Karplus/STK foundation**, the biggest missing pieces now are:

```text
Three-string coupling matrix
Bridge mobility/admittance model
Pedal resonance matrix
Multi-point hammer contact
```

Those usually produce a larger audible improvement than increasing the soundboard from 50 modes to 200+ modes.