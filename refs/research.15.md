A compact DSP parameter table is exactly what I'd use for runtime model switching. Instead of storing huge modal datasets per piano, store a small set of multipliers that drive:

```text
Hammer
Strings
Bridge
Soundboard
Duplex
Pedal
Radiation
```

# Compact Piano DSP Parameters

```c
typedef struct
{
    float hammerK;
    float hammerExponent;

    float inharmonicity;

    float stringDetune;

    float bridgeCoupling;

    float boardBrightness;
    float boardQ;

    float duplexGain;

    float resonanceGain;

    float radiationHF;

} PianoDSP;
```

| Piano | K | Exp | Inharm | Detune | Bridge | Bright | Q | Duplex | Resonance | HF |
|---------|---------:|---------:|---------:|---------:|---------:|---------:|---------:|---------:|---------:|---------:|
| Steinway D Hamburg | 1.00 | 1.00 | 1.00 | 0.35 | 1.00 | 1.00 | 1.00 | 0.80 | 1.00 | 1.00 |
| Steinway D NY | 1.10 | 1.05 | 1.05 | 0.40 | 1.05 | 1.12 | 1.00 | 0.85 | 1.00 | 1.10 |
| Steinway B | 0.95 | 1.00 | 0.95 | 0.30 | 1.00 | 0.95 | 1.05 | 0.75 | 1.05 | 0.95 |
| Steinway O | 0.90 | 0.95 | 0.90 | 0.25 | 0.95 | 0.90 | 1.10 | 0.65 | 1.05 | 0.90 |
| Bosendorfer 290 | 0.85 | 0.90 | 0.85 | 0.20 | 1.15 | 0.80 | 1.20 | 0.60 | 1.30 | 0.80 |
| Bosendorfer 225 | 0.88 | 0.92 | 0.88 | 0.22 | 1.10 | 0.82 | 1.15 | 0.65 | 1.20 | 0.82 |
| Yamaha CFX | 1.20 | 1.10 | 1.15 | 0.45 | 1.10 | 1.25 | 0.95 | 1.00 | 0.95 | 1.25 |
| Yamaha C7 | 1.30 | 1.15 | 1.20 | 0.50 | 1.15 | 1.35 | 0.90 | 1.05 | 0.90 | 1.35 |
| Yamaha S6X | 1.15 | 1.05 | 1.05 | 0.40 | 1.05 | 1.15 | 1.00 | 0.90 | 1.00 | 1.15 |
| Yamaha U3 | 1.20 | 1.10 | 1.10 | 0.50 | 0.90 | 1.20 | 0.85 | 0.25 | 0.80 | 1.25 |
| Fazioli F308 | 1.15 | 1.10 | 1.10 | 0.30 | 1.05 | 1.10 | 1.15 | 1.20 | 1.15 | 1.15 |
| Fazioli F278 | 1.10 | 1.05 | 1.05 | 0.28 | 1.05 | 1.08 | 1.10 | 1.10 | 1.10 | 1.10 |
| Bechstein D282 | 1.00 | 1.00 | 1.02 | 0.22 | 1.00 | 1.15 | 1.10 | 0.95 | 1.00 | 1.10 |
| Bechstein C234 | 0.95 | 0.98 | 0.95 | 0.20 | 0.98 | 1.05 | 1.10 | 0.90 | 1.00 | 1.00 |
| Bluthner Model 1 | 0.90 | 0.95 | 0.92 | 0.25 | 0.95 | 0.95 | 1.20 | 1.40 | 1.10 | 0.95 |
| Mason Hamlin CC | 1.00 | 1.00 | 1.00 | 0.35 | 1.10 | 0.90 | 1.25 | 0.80 | 1.20 | 0.90 |
| Kawai SKEX | 0.98 | 0.98 | 0.98 | 0.30 | 1.00 | 0.92 | 1.15 | 0.90 | 1.10 | 0.95 |
| Baldwin SD10 | 1.05 | 1.00 | 1.00 | 0.35 | 1.05 | 1.00 | 1.15 | 0.85 | 1.10 | 1.00 |
| Petrof P284 | 0.85 | 0.90 | 0.88 | 0.25 | 0.95 | 0.85 | 1.20 | 0.70 | 1.15 | 0.85 |
| Grotrian Royal | 0.95 | 0.98 | 0.95 | 0.30 | 1.00 | 0.95 | 1.18 | 0.95 | 1.10 | 0.95 |

---

# Runtime Application

```c
k =
baseHammerK *
model->hammerK;

p =
baseHammerExponent *
model->hammerExponent;

B =
baseInharmonicity *
model->inharmonicity;

detune =
model->stringDetune;

bridge =
baseBridgeCoupling *
model->bridgeCoupling;

modeGain *=
model->boardBrightness;

modeQ *=
model->boardQ;

duplex *=
model->duplexGain;

sympathetic *=
model->resonanceGain;
```

---

# Recommended Base Engine

```c
baseHammerK         = 180000.0f;
baseHammerExponent  = 2.8f;

baseInharmonicity   = 1.0f;

baseBridgeCoupling  = 1.0f;

baseBoardQ          = 80.0f;

baseDuplexGain      = 0.03f;

basePedalGain       = 0.20f;
```

---

# Ultra-Compact Preset Version

If memory matters:

```c
typedef struct
{
    uint8_t hammer;
    uint8_t brightness;
    uint8_t resonance;
    uint8_t duplex;
    uint8_t character;
} PianoPreset;
```

Example:

```c
{
    180, // hammer
    220, // brightness
    100, // resonance
    140, // duplex
    255  // character
}
```

This can be unpacked into the full DSP structure at load time and gives you all 20 piano personalities while keeping the core STK/Karplus architecture identical.