Hammer hardness is where most piano models become recognisably "piano".

Most implementations do:

```c
excitation *= velocity;
```

But a real piano hammer behaves more like a **nonlinear viscoelastic contact**.

As velocity increases:

```text
Hammer compresses more
Contact time decreases
Higher partials increase
Attack noise increases
Spectral centroid rises
```

Research on piano physical modelling consistently identifies hammer-string interaction as a major source of piano timbre variation. [1](http://legacy.spa.aalto.fi/research/asp/piano/)[2](https://hal.science/hal-03235388v1/document)

---

# Add Hammer Model

```c
typedef struct
{
    float hardness;

    float mass;

    float contactTime;

    float brightness;

    float noiseAmount;

} HammerModel;
```

---

# Example Presets

Steinway

```c
HammerModel steinwayHammer =
{
    0.75f,
    9.5f,
    1.25f,
    1.00f,
    0.03f
};
```

Bosendorfer

```c
HammerModel bosendorferHammer =
{
    0.65f,
    10.5f,
    1.35f,
    0.85f,
    0.02f
};
```

Yamaha C7

```c
HammerModel yamahaC7Hammer =
{
    0.90f,
    8.8f,
    1.05f,
    1.25f,
    0.05f
};
```

Fazioli

```c
HammerModel fazioliHammer =
{
    0.82f,
    9.2f,
    1.10f,
    1.15f,
    0.03f
};
```

---

# Velocity-Dependent Contact Time

Real pianos shorten hammer contact time as strike velocity increases.

Very important.

```c
static inline float
hammer_contact_time(
    HammerModel* hammer,
    float velocity)
{
    return
        hammer->contactTime /
        (1.0f +
         hammer->hardness *
         velocity);
}
```

Example:

```text
pp  -> 1.20 ms

mf  -> 0.90 ms

ff  -> 0.55 ms
```

---

# Hardness-Dependent Spectral Tilt

This determines how much HF energy enters the string.

```c
static inline float
hammer_brightness(
    HammerModel* hammer,
    float velocity)
{
    return
        1.0f +
        hammer->brightness *
        velocity *
        hammer->hardness;
}
```

---

# Excitation Pulse

Instead of a click:

```c
impulse = 1.0f;
```

Generate a hammer pulse.

```c
float hammer_pulse(
    float t,
    float contactTime)
{
    float x =
        t / contactTime;

    if(x > 1.0f)
        return 0.0f;

    return
        sinf(
            x *
            (float)M_PI);
}
```

---

# Generate Hammer Buffer

```c
void create_hammer_pulse(
    float* buffer,
    int samples,
    float contactTime,
    float sampleRate)
{
    for(int i=0;i<samples;i++)
    {
        float t =
            (float)i /
            sampleRate;

        buffer[i] =
            hammer_pulse(
                t,
                contactTime);
    }
}
```

---

# Frequency-Dependent Excitation

Real hammers do not excite all string modes equally.

Approximation:

```c
float hammer_mode_gain(
    float partialFreq,
    float hardness,
    float velocity)
{
    float cutoff =
        1000.0f +
        10000.0f *
        hardness *
        velocity;

    return
        expf(
           -partialFreq /
            cutoff);
}
```

---

# Example Results

Soft strike:

```text
Cutoff ≈ 1500 Hz
```

Hard strike:

```text
Cutoff ≈ 8000 Hz
```

Produces the characteristic piano brightness jump.

---

# Couple Hammer Into Soundboard Modes

Most models already have:

```c
modeWeight =
    bridgeWeight *
    velocityWeight;
```

Add:

```c
hammerWeight =
    hammer_mode_gain(
        mode->freq,
        hammer->hardness,
        velocity);
```

---

Full equation:

```c
weight =
    bridgeWeight *
    velocityWeight *
    hammerWeight;
```

---

# Extended Mode Structure

```c
typedef struct
{
    float freq;

    float q;

    float gain;

    float bridgeCenter;

    float bridgeWidth;

    float velocitySensitivity;

    float hammerSensitivity;

    float radiation;

    float pan;

} ModalMode;
```

---

# Hammer Contribution

```c
static inline float
hammer_weight(
    const ModalMode* mode,
    const HammerModel* hammer,
    float velocity)
{
    float normFreq =
        mode->freq /
        6000.0f;

    return
        1.0f +
        mode->hammerSensitivity *
        hammer->hardness *
        velocity *
        normFreq;
}
```

---

# Final Modal Weight

```c
static inline float
modal_weight(
    const ModalMode* mode,
    const HammerModel* hammer,
    float bridgePos,
    float velocity)
{
    float spatial =
        bridge_weight(
            mode,
            bridgePos);

    float vel =
        velocity_weight(
            mode,
            velocity);

    float ham =
        hammer_weight(
            mode,
            hammer,
            velocity);

    return
        spatial *
        vel *
        ham;
}
```

---

# High-End Research Style

Store hardness layers per hammer strike.

```c
typedef struct
{
    float velocity;

    float contactTime;

    float stiffness;

    float damping;

} HammerLayer;
```

Example:

```c
HammerLayer layers[] =
{
    {0.10f,1.50f,0.30f,1.00f},
    {0.30f,1.20f,0.45f,0.95f},
    {0.50f,1.00f,0.65f,0.90f},
    {0.70f,0.80f,0.90f,0.85f},
    {1.00f,0.55f,1.30f,0.75f}
};
```

Interpolate between layers:

```c
k = lerp(layerA.stiffness,
         layerB.stiffness,
         alpha);
```

This is much closer to how real piano hammers behave because the felt becomes progressively stiffer as compression increases.

---

# The Next Major Upgrade

After:

```text
✓ 50 modal soundboard
✓ note-dependent bridge coupling
✓ velocity coupling
✓ hammer hardness
```

the next biggest realism jump is usually:

```text
3-string coupling matrix
+
two-stage decay
+
duplex scaling resonators
+
pedal resonance network
```

Those four features create the characteristic "alive" behaviour that separates a physically modelled piano from a sophisticated string synthesiser.