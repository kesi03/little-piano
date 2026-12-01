This is arguably the **single biggest improvement** you can make beyond a generic modal bank.

Most piano models do:

```c
output += mode[i].coupling * mode_output;
```

for every note.

A real piano does not behave this way.

The bridge is long and distributed across the soundboard. A0 drives one region of the board, C4 another, C8 another. Research on piano bridge mobility and soundboard modal behaviour shows that bridge excitation varies strongly with position and frequency. [1](https://github.com/DatanoiseTV/epi/blob/main/docs/research/piano-soundboard-and-coupling.md)[2](https://github.com/mgth/unsampled-piano/blob/main/research_notes/piano_physical_synthesis/soundboard_radiation.md)

Instead we want:

```c
coupling =
    note_dependent_coupling(
        midiNote,
        modeIndex);
```

---

# Modal Mode

```c
typedef struct
{
    float freq;
    float q;
    float gain;

    float bassCoupling;
    float midCoupling;
    float trebleCoupling;

} ModalMode;
```

---

# Simple 3-Zone System

```c
float mode_coupling(
    const ModalMode* mode,
    int midiNote)
{
    if(midiNote < 36)
        return mode->bassCoupling;

    if(midiNote < 72)
        return mode->midCoupling;

    return mode->trebleCoupling;
}
```

---

# Example Modes

```c
{
    55.0f,
    60.0f,
    1.0f,

    1.0f,
    0.6f,
    0.2f
}
```

Meaning:

```text
55 Hz board mode

Strongly excited by bass strings
Moderately by middle strings
Barely by treble strings
```

---

# Better 8-Zone Bridge

This starts feeling like a real piano.

```c
#define BRIDGE_ZONES 8

typedef struct
{
    float freq;
    float q;
    float gain;

    float coupling[BRIDGE_ZONES];

} ModalMode;
```

---

# Zone Mapping

```c
static int note_to_zone(
    int note)
{
    int zone =
        (note * BRIDGE_ZONES) / 88;

    if(zone >= BRIDGE_ZONES)
        zone = BRIDGE_ZONES - 1;

    return zone;
}
```

---

# Example Low Mode

```c
{
    55.0f,
    60.0f,
    1.0f,

    {
        1.00f,
        0.95f,
        0.85f,
        0.65f,
        0.40f,
        0.25f,
        0.15f,
        0.05f
    }
}
```

Low board mode.

Mainly excited by bass strings.

---

# Example Mid Mode

```c
{
    700.0f,
    95.0f,
    0.50f,

    {
        0.40f,
        0.60f,
        0.85f,
        1.00f,
        0.95f,
        0.75f,
        0.50f,
        0.20f
    }
}
```

Mainly middle-register notes.

---

# Example Treble Mode

```c
{
    5500.0f,
    70.0f,
    0.20f,

    {
        0.05f,
        0.10f,
        0.20f,
        0.40f,
        0.65f,
        0.85f,
        1.00f,
        0.95f
    }
}
```

Mostly upper bridge excitation.

---

# Gaussian Bridge Model

Rather than storing huge tables:

```c
typedef struct
{
    float freq;
    float q;
    float gain;

    float bridgeCenter;
    float bridgeWidth;

} ModalMode;
```

---

# Compute Coupling

```c
static inline float coupling(
    const ModalMode* mode,
    float bridgePosition)
{
    float dx =
        bridgePosition -
        mode->bridgeCenter;

    return expf(
        -(dx * dx) /
        (2.0f *
         mode->bridgeWidth *
         mode->bridgeWidth));
}
```

---

# Note To Bridge Position

```c
static inline float note_position(
    int midiNote)
{
    return (float)midiNote / 87.0f;
}
```

---

# Example Modal Definitions

Bass mode:

```c
{
    55.0f,
    60.0f,
    1.0f,

    0.10f,
    0.20f
}
```

Middle mode:

```c
{
    700.0f,
    90.0f,
    0.55f,

    0.50f,
    0.15f
}
```

Treble mode:

```c
{
    4500.0f,
    75.0f,
    0.20f,

    0.85f,
    0.10f
}
```

---

# Processing

```c
float bridgePos =
    note_position(midiNote);

for(int i = 0; i < NUM_MODES; i++)
{
    float weight =
        coupling(
            &board->modes[i],
            bridgePos);

    output +=
        weight *
        modal_tick(
            &board->modes[i],
            bridgeForce);
}
```

---

# Full Pianoteq-Style Mode

```c
typedef struct
{
    float freq;

    float q;

    float gain;

    float bridgeCenter;

    float bridgeWidth;

    float pan;

    float radiation;

} ModalMode;
```

Each mode now has:

```text
Frequency
Decay rate
Amplitude
Bridge position
Spatial extent
Stereo position
Radiation efficiency
```

Example:

```c
{
    323.0f,     // freq
    88.0f,      // q
    0.63f,      // gain
    0.42f,      // bridge center
    0.11f,      // bridge width
   -0.15f,      // pan
    0.78f       // radiation
}
```

This architecture tends to produce the characteristic effect where:

```text
A0 excites mostly bass modes
C3 excites mixed modes
C5 excites mid/treble modes
C8 excites mostly local treble modes
```

which is one of the subtle behaviours missing from most Karplus-Strong pianos and one reason many otherwise excellent waveguide models still sound more like a generic string instrument than a piano.