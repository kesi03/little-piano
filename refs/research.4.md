Once you add **Q**, **gain**, and **bridge-coupling**, you're no longer making a generic resonator bank. You're building a simplified bridge-admittance model.

I'd store each mode as:

```c
typedef struct
{
    float freq;
    float q;
    float gain;
    float coupling;
} ModalMode;
```

# Steinway D Hamburg

Reference neutral model.

```c
static const ModalMode STEINWAY_D[20] =
{
    {  55, 42, 1.00f, 1.00f },
    {  73, 45, 0.95f, 0.98f },
    {  92, 48, 0.92f, 0.96f },
    { 110, 52, 0.88f, 0.95f },
    { 128, 55, 0.84f, 0.93f },

    { 146, 58, 0.80f, 0.92f },
    { 167, 60, 0.75f, 0.90f },
    { 190, 62, 0.72f, 0.88f },
    { 215, 65, 0.68f, 0.85f },
    { 245, 68, 0.64f, 0.83f },

    { 278, 72, 0.60f, 0.80f },
    { 315, 75, 0.57f, 0.78f },
    { 355, 80, 0.54f, 0.76f },
    { 400, 84, 0.50f, 0.74f },
    { 450, 88, 0.47f, 0.72f },

    { 505, 90, 0.44f, 0.70f },
    { 565, 95, 0.41f, 0.68f },
    { 630,100, 0.39f, 0.66f },
    { 700,102, 0.36f, 0.64f },
    { 775,105, 0.34f, 0.60f }
};
```

---

# Bosendorfer 290

Long sustain, large board, strong low-frequency energy.

```c
static const ModalMode BOSENDORFER_290[20] =
{
    {  46, 60, 1.30f, 1.20f },
    {  59, 62, 1.25f, 1.18f },
    {  71, 65, 1.20f, 1.16f },
    {  84, 68, 1.15f, 1.14f },
    {  97, 70, 1.10f, 1.12f },

    { 111, 75, 1.05f, 1.10f },
    { 126, 80, 1.00f, 1.08f },
    { 142, 85, 0.96f, 1.05f },
    { 160, 90, 0.92f, 1.02f },
    { 180, 95, 0.88f, 1.00f },

    { 202,100, 0.84f, 0.98f },
    { 226,105, 0.80f, 0.96f },
    { 252,110, 0.76f, 0.94f },
    { 281,115, 0.72f, 0.92f },
    { 312,120, 0.68f, 0.90f },

    { 346,122, 0.64f, 0.88f },
    { 383,125, 0.61f, 0.86f },
    { 423,128, 0.58f, 0.84f },
    { 467,130, 0.55f, 0.82f },
    { 515,132, 0.52f, 0.80f }
};
```

---

# Yamaha C7

Brighter, more attack-oriented.

```c
static const ModalMode YAMAHA_C7[20] =
{
    {  62, 35, 0.95f, 1.15f },
    {  83, 38, 0.93f, 1.14f },
    { 104, 40, 0.91f, 1.13f },
    { 126, 42, 0.89f, 1.12f },
    { 149, 45, 0.87f, 1.11f },

    { 173, 50, 0.84f, 1.10f },
    { 198, 55, 0.82f, 1.08f },
    { 225, 58, 0.80f, 1.06f },
    { 254, 60, 0.78f, 1.04f },
    { 285, 65, 0.75f, 1.02f },

    { 319, 70, 0.72f, 1.00f },
    { 356, 74, 0.69f, 0.98f },
    { 396, 76, 0.66f, 0.96f },
    { 440, 80, 0.63f, 0.94f },
    { 488, 82, 0.60f, 0.92f },

    { 541, 85, 0.57f, 0.90f },
    { 599, 88, 0.54f, 0.88f },
    { 663, 90, 0.51f, 0.86f },
    { 734, 92, 0.48f, 0.84f },
    { 812, 95, 0.45f, 0.82f }
};
```

---

# Fazioli F308

Extremely efficient bridge and very uniform sustain.

```c
static const ModalMode FAZIOLI_F308[20] =
{
    {  52, 55, 1.05f, 1.05f },
    {  69, 60, 1.02f, 1.04f },
    {  86, 65, 1.00f, 1.03f },
    { 104, 70, 0.98f, 1.02f },
    { 123, 75, 0.95f, 1.01f },

    { 143, 80, 0.92f, 1.00f },
    { 164, 85, 0.89f, 0.99f },
    { 186, 90, 0.86f, 0.98f },
    { 210, 95, 0.83f, 0.97f },
    { 236,100, 0.80f, 0.96f },

    { 264,105, 0.77f, 0.95f },
    { 295,110, 0.74f, 0.94f },
    { 329,115, 0.71f, 0.93f },
    { 367,118, 0.68f, 0.92f },
    { 409,120, 0.65f, 0.91f },

    { 456,122, 0.62f, 0.90f },
    { 508,124, 0.59f, 0.89f },
    { 566,126, 0.56f, 0.88f },
    { 631,128, 0.53f, 0.87f },
    { 703,130, 0.50f, 0.86f }
};
```

---

# Generic High-Frequency Generator

Instead of manually storing all 50 modes:

```c
void generate_high_modes(
    ModalMode* modes,
    int start,
    float firstFreq)
{
    float f = firstFreq;

    for(int i=start; i<50; i++)
    {
        f *= 1.08f;

        modes[i].freq = f;

        modes[i].q =
            90.0f +
            (float)(i-start);

        modes[i].gain =
            0.5f *
            sqrtf(firstFreq/f);

        modes[i].coupling =
            0.85f -
            0.01f*(i-start);
    }
}
```

---

# Pianoteq-Style Improvement

Don't derive gain from frequency.

Store measured values:

```c
typedef struct
{
    float freq;
    float q;
    float gain;
    float coupling;
    float pan;
} ModalMode;
```

Example:

```c
{
    278.0f,
    75.0f,
    0.63f,
    0.80f,
   -0.15f
}
```

Now each mode has:

```text
Frequency
Decay rate
Amplitude
Bridge admittance
Spatial position
```

This is essentially a reduced-order modal physical model and is where a modern STK/Karplus piano starts approaching the realism of dedicated piano modelling engines. The next major jump after this is not more modes, but adding **note-dependent bridge coupling**, so A0 excites a different subset of soundboard modes than C8. That change is often larger than going from 50 to 200 modes.