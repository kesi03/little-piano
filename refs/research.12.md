If I were writing a **compact but high-quality piano hammer** for a real-time STK/Karplus piano, I'd stop before full Bouc-Wen hysteresis and use:

```text
✓ Nonlinear felt compression
✓ Velocity-dependent stiffness
✓ Hysteresis memory
✓ Felt recovery
✓ Contact-width brightness
```

This is about 95% of the audible benefit for 10% of the complexity.

```c
typedef struct
{
    float mass;

    float stiffness;
    float exponent;
    float damping;

    float hysteresis;

    float memory;
    float previousCompression;

} Hammer;
```

---

### Initialisation

```c
void hammer_init(Hammer* h)
{
    h->mass       = 0.0095f;

    h->stiffness  = 180000.0f;
    h->exponent   = 2.8f;
    h->damping    = 20.0f;

    h->hysteresis = 0.20f;

    h->memory = 0.0f;
    h->previousCompression = 0.0f;
}
```

---

### Update Memory

Provides:

```text
felt recovery
compression history
hysteresis
```

```c
static inline void
hammer_update_memory(
    Hammer* h,
    float compression)
{
    h->memory =
        0.995f * h->memory +
        0.005f * compression;
}
```

---

### Velocity-Dependent Stiffness

Soft notes:

```text
soft felt
```

Hard notes:

```text
stiff felt
```

```c
static inline float
hammer_stiffness(
    Hammer* h,
    float velocity)
{
    return
        h->stiffness *
        (1.0f +
         2.5f * velocity);
}
```

---

### Velocity-Dependent Exponent

```c
static inline float
hammer_exponent(
    Hammer* h,
    float velocity)
{
    return
        h->exponent +
        0.8f * velocity;
}
```

---

### Hysteresis

Loading force exceeds unloading force.

```c
static inline float
hammer_hysteresis(
    Hammer* h,
    float compression)
{
    float factor = 1.0f;

    if(compression <
       h->previousCompression)
    {
        factor -= h->hysteresis;
    }

    h->previousCompression =
        compression;

    return factor;
}
```

---

### Core Force Equation

```c
static inline float
hammer_force(
    Hammer* h,
    float compression,
    float relativeVelocity,
    float strikeVelocity)
{
    if(compression <= 0.0f)
        return 0.0f;

    hammer_update_memory(
        h,
        compression);

    float k =
        hammer_stiffness(
            h,
            strikeVelocity);

    float p =
        hammer_exponent(
            h,
            strikeVelocity);

    float effectiveCompression =
        compression
        -
        0.30f * h->memory;

    if(effectiveCompression < 0.0f)
        effectiveCompression = 0.0f;

    float springForce =
        k *
        powf(
            effectiveCompression,
            p);

    float dampingForce =
        h->damping *
        relativeVelocity;

    float hysteresis =
        hammer_hysteresis(
            h,
            compression);

    return
        hysteresis *
        springForce
        +
        dampingForce;
}
```

---

### Example Integration Loop

```c
float compression =
    hammerPos -
    stringPos;

float relativeVelocity =
    hammerVel -
    stringVel;

float force =
    hammer_force(
        &hammer,
        compression,
        relativeVelocity,
        noteVelocity);
```

---

### Contact Width Filter

This is arguably the cheapest realism improvement after the hammer itself.

```c
static inline float
hammer_brightness(
    float velocity)
{
    return
        1000.0f +
        9000.0f *
        velocity;
}
```

Apply after excitation:

```c
excitation =
    onepole_lp(
        excitation,
        hammer_brightness(
            velocity));
```

Result:

```text
pp  ≈ 1 kHz
mf  ≈ 5 kHz
ff  ≈ 10 kHz
```

---

### Suggested Presets

```c
Hammer STEINWAY =
{
    .mass       = 0.0095f,
    .stiffness  = 180000.0f,
    .exponent   = 2.8f,
    .damping    = 20.0f,
    .hysteresis = 0.20f
};

Hammer BOSENDORFER =
{
    .mass       = 0.0105f,
    .stiffness  = 150000.0f,
    .exponent   = 2.6f,
    .damping    = 22.0f,
    .hysteresis = 0.25f
};

Hammer YAMAHA_C7 =
{
    .mass       = 0.0088f,
    .stiffness  = 230000.0f,
    .exponent   = 3.1f,
    .damping    = 17.0f,
    .hysteresis = 0.15f
};

Hammer FAZIOLI =
{
    .mass       = 0.0092f,
    .stiffness  = 210000.0f,
    .exponent   = 3.0f,
    .damping    = 18.0f,
    .hysteresis = 0.18f
};
```

This is about the smallest hammer model I'd use for a serious piano. Combined with your:
- 3 coupled strings
- note-dependent bridge coupling
- velocity-dependent modal excitation
- 50-mode soundboard
- duplex scaling

it should already sound substantially more like a piano than a generic Karplus-Strong string instrument.