For physical modelling, I'd define a model structure that describes the piano rather than hardcoding separate DSP. Most famous pianos differ in:

```text
Hammer hardness
String detune
Inharmonicity
Soundboard brightness
Soundboard Q
Duplex scaling
Pedal resonance
Stereo width
```

Here's a practical starting set of 20 models for a Karplus/STK piano engine.

```c
typedef struct
{
    const char* name;

    float hammerHardness;

    float inharmonicity;

    float detuneCents;

    float soundboardBrightness;

    float soundboardQ;

    float duplexAmount;

    float resonanceAmount;

    float stereoWidth;

} PianoModel;
```

---

## 20 Piano Models

```c
PianoModel models[] =
{
    {
        "Steinway D Hamburg",
        0.72f,
        1.00f,
        0.35f,
        1.00f,
        1.00f,
        0.80f,
        1.00f,
        1.00f
    },

    {
        "Steinway D New York",
        0.80f,
        1.05f,
        0.40f,
        1.12f,
        1.00f,
        0.85f,
        1.00f,
        1.00f
    },

    {
        "Steinway B",
        0.70f,
        0.95f,
        0.30f,
        0.95f,
        1.05f,
        0.75f,
        1.05f,
        0.95f
    },

    {
        "Steinway O",
        0.65f,
        0.90f,
        0.25f,
        0.90f,
        1.10f,
        0.65f,
        1.05f,
        0.90f
    },

    {
        "Bosendorfer 290",
        0.60f,
        0.85f,
        0.20f,
        0.80f,
        1.20f,
        0.60f,
        1.30f,
        1.10f
    },

    {
        "Bosendorfer 225",
        0.62f,
        0.88f,
        0.22f,
        0.82f,
        1.15f,
        0.65f,
        1.20f,
        1.05f
    },

    {
        "Yamaha CFX",
        0.90f,
        1.15f,
        0.45f,
        1.25f,
        0.95f,
        1.00f,
        0.95f,
        1.10f
    },

    {
        "Yamaha C7",
        0.95f,
        1.20f,
        0.50f,
        1.35f,
        0.90f,
        1.05f,
        0.90f,
        1.00f
    },

    {
        "Yamaha S6X",
        0.80f,
        1.05f,
        0.40f,
        1.15f,
        1.00f,
        0.90f,
        1.00f,
        1.05f
    },

    {
        "Yamaha U3",
        0.85f,
        1.10f,
        0.50f,
        1.20f,
        0.85f,
        0.25f,
        0.80f,
        0.70f
    },

    {
        "Fazioli F308",
        0.88f,
        1.10f,
        0.30f,
        1.10f,
        1.15f,
        1.20f,
        1.15f,
        1.15f
    },

    {
        "Fazioli F278",
        0.85f,
        1.05f,
        0.28f,
        1.08f,
        1.10f,
        1.10f,
        1.10f,
        1.10f
    },

    {
        "Bechstein D282",
        0.75f,
        1.02f,
        0.22f,
        1.15f,
        1.10f,
        0.95f,
        1.00f,
        1.05f
    },

    {
        "Bechstein C234",
        0.70f,
        0.95f,
        0.20f,
        1.05f,
        1.10f,
        0.90f,
        1.00f,
        1.00f
    },

    {
        "Bluethner Model 1",
        0.65f,
        0.92f,
        0.25f,
        0.95f,
        1.20f,
        1.40f,
        1.10f,
        1.00f
    },

    {
        "Mason Hamlin CC",
        0.70f,
        1.00f,
        0.35f,
        0.90f,
        1.25f,
        0.80f,
        1.20f,
        1.05f
    },

    {
        "Kawai SKEX",
        0.72f,
        0.98f,
        0.30f,
        0.92f,
        1.15f,
        0.90f,
        1.10f,
        1.05f
    },

    {
        "Baldwin SD10",
        0.78f,
        1.00f,
        0.35f,
        1.00f,
        1.15f,
        0.85f,
        1.10f,
        1.05f
    },

    {
        "Petrof P284",
        0.60f,
        0.88f,
        0.25f,
        0.85f,
        1.20f,
        0.70f,
        1.15f,
        1.00f
    },

    {
        "Grotrian Concert Royal",
        0.68f,
        0.95f,
        0.30f,
        0.95f,
        1.18f,
        0.95f,
        1.10f,
        1.05f
    }
};
```

---

## Mapping Into The 50-Mode Soundboard

Use brightness to tilt modal gains:

```c
gain =
    (1.0f / sqrtf(freq))
    *
    powf(
        freq / 1000.0f,
        model->soundboardBrightness - 1.0f);
```

---

## Mapping Into Q Values

```c
q =
    baseQ *
    model->soundboardQ;
```

Example:

```c
Steinway D      1.00
Bosendorfer     1.20
MasonHamlin     1.25
```

Higher values create longer board resonance.

---

## Inharmonicity Mapping

```c
B =
    baseB *
    model->inharmonicity;
```

Example:

```c
Yamaha C7      1.20
Steinway D     1.00
Bosendorfer    0.85
```

---

## Three-String Detuning

```c
float d =
    model->detuneCents;

string1 = 0.0f;
string2 = +d;
string3 = -d;
```

---

## Duplex Scaling

```c
duplexGain =
    0.02f *
    model->duplexAmount;
```

Example:

```c
Bluethner       1.40
Fazioli         1.20
Steinway        0.80
```

---

## Resonance Amount

Apply to pedal and sympathetic resonators.

```c
sympatheticLevel =
    baseResonance *
    model->resonanceAmount;
```

---

## Model Selection

```c
enum
{
    STEINWAY_D_HAMBURG,
    STEINWAY_D_NY,
    STEINWAY_B,
    STEINWAY_O,
    BOSENDORFER_290,
    BOSENDORFER_225,
    YAMAHA_CFX,
    YAMAHA_C7,
    YAMAHA_S6X,
    YAMAHA_U3,
    FAZIOLI_F308,
    FAZIOLI_F278,
    BECHSTEIN_D282,
    BECHSTEIN_C234,
    BLUETHNER_MODEL1,
    MASON_HAMLIN_CC,
    KAWAI_SKEX,
    BALDWIN_SD10,
    PETROF_P284,
    GROTRIAN_CONCERT_ROYAL
};
```

This gives you a useful first-generation physical-model library where all 20 instruments share the same DSP engine but produce perceptibly different behaviour through parameterised hammer, string, soundboard, duplex, and resonance characteristics. The next level would be giving each model its own 50-mode frequency table and bridge-admittance curve rather than just scaling a common soundboard. That gets much closer to Pianoteq-style instrument modelling.