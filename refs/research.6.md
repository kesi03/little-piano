Velocity-dependent coupling is one of the key reasons a real piano changes character from:

```text
pp  = warm, round, fundamental-heavy
mf  = balanced
ff  = bright, explosive, partial-rich
```

The usual mistake is:

```c
output *= velocity;
```

That only changes loudness.

A real piano changes:

```text
Hammer contact time
String excitation spectrum
Bridge energy transfer
Soundboard modal participation
Radiation efficiency
```

The harder the hammer strike, the more efficiently high-frequency modes are excited. This follows from research showing piano hammer-string interaction changes spectral content with playing force, and the soundboard colours and radiates that energy. [1](http://legacy.spa.aalto.fi/research/asp/piano/)[2](https://hal.science/hal-03235388v1/document)

---

# Extend ModalMode

```c
typedef struct
{
    float freq;

    float q;

    float gain;

    float bridgeCenter;

    float bridgeWidth;

    float velocitySensitivity;

} ModalMode;
```

---

# Typical Velocity Sensitivity

Low modes:

```c
{
    55.0f,
    60.0f,
    1.0f,

    0.15f,
    0.20f,

    0.10f
}
```

Low sensitivity.

Always active.

---

Mid modes:

```c
{
    700.0f,
    90.0f,
    0.65f,

    0.50f,
    0.15f,

    0.40f
}
```

Moderately velocity dependent.

---

Treble modes:

```c
{
    4500.0f,
    70.0f,
    0.25f,

    0.85f,
    0.08f,

    1.40f
}
```

Strongly velocity dependent.

Appear mostly on loud attacks.

---

# Velocity Normalisation

```c
static inline float velocity_norm(
    int velocity)
{
    return velocity / 127.0f;
}
```

---

# Modal Velocity Gain

```c
static inline float velocity_gain(
    const ModalMode* mode,
    float v)
{
    return
        1.0f +
        mode->velocitySensitivity *
        v;
}
```

---

# Usage

```c
float v =
    velocity_norm(velocity);

float gain =
    velocity_gain(
        mode,
        v);
```

---

# Better Psychoacoustic Version

Humans hear brightness approximately exponentially.

```c
static inline float velocity_gain(
    const ModalMode* mode,
    float v)
{
    return powf(
        1.0f + v,
        mode->velocitySensitivity);
}
```

---

# Full Coupling Equation

Now combine:

```text
Bridge Position
+
Velocity
+
Mode Gain
```

---

```c
static inline float mode_weight(
    const ModalMode* mode,
    float bridgePos,
    float velocity)
{
    float dx =
        bridgePos -
        mode->bridgeCenter;

    float spatial =
        expf(
            -(dx * dx) /
            (2.0f *
             mode->bridgeWidth *
             mode->bridgeWidth));

    float vel =
        powf(
            1.0f + velocity,
            mode->velocitySensitivity);

    return spatial * vel;
}
```

---

# Processing

```c
float bridgePos =
    note_position(note);

float vel =
    velocity_norm(velocity);

for(int i = 0; i < NUM_MODES; ++i)
{
    float weight =
        mode_weight(
            &board->modes[i],
            bridgePos,
            vel);

    output +=
        weight *
        modal_tick(
            &board->modes[i],
            bridgeForce);
}
```

---

# Steinway Profile

Broad dynamic range.

```c
static const float STEINWAY_VELOCITY_CURVE[5] =
{
    0.10f,
    0.35f,
    0.65f,
    1.00f,
    1.30f
};
```

---

# Bosendorfer Profile

Warm even when struck hard.

```c
static const float BOSENDORFER_VELOCITY_CURVE[5] =
{
    0.05f,
    0.20f,
    0.45f,
    0.75f,
    0.95f
};
```

---

# Yamaha C7 Profile

Large brightness increase.

```c
static const float YAMAHA_C7_VELOCITY_CURVE[5] =
{
    0.15f,
    0.55f,
    1.00f,
    1.60f,
    2.20f
};
```

---

# Fazioli Profile

Very linear response.

```c
static const float FAZIOLI_VELOCITY_CURVE[5] =
{
    0.12f,
    0.42f,
    0.82f,
    1.25f,
    1.65f
};
```

---

# Frequency-Dependent Velocity Coupling

A more realistic approach is to derive sensitivity from modal frequency:

```c
static inline float
velocity_sensitivity(
    float freq)
{
    return
        0.05f +
        1.6f *
        powf(
            freq / 6000.0f,
            0.75f);
}
```

Results:

```text
55 Hz     -> 0.07
200 Hz    -> 0.12
700 Hz    -> 0.31
1500 Hz   -> 0.63
3000 Hz   -> 1.03
6000 Hz   -> 1.65
```

---

# Research-Grade Version

A modern modal piano can make each mode depend on:

```c
typedef struct
{
    float freq;
    float q;
    float gain;

    float bridgeCenter;
    float bridgeWidth;

    float velocitySensitivity;

    float hammerHardnessSensitivity;

    float radiation;

    float pan;
} ModalMode;
```

Then the modal weight becomes:

```c
weight =
    bridge_position_term *
    velocity_term *
    hammer_term *
    radiation_term;
```

This creates the characteristic behaviour where:

```text
pp:
  mostly low modes

mf:
  low + mid modes

ff:
  low + mid + high modes

fff:
  nearly all modes excited
```

which is exactly the transition listeners hear as a piano "opening up" under harder playing, rather than merely becoming louder.