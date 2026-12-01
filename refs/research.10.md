You're already beyond most academic piano models. The next improvements are not "more modes", but **energy pathways** that create the behaviours pianists recognise instantly.

# 1. Three-String Coupling Matrix

Most models:

```c
s1
s2
s3
```

run independently.

Instead:

```c
typedef struct
{
    float k12;
    float k13;
    float k23;
} StringCoupling;
```

Energy transfer:

```c
f12 = k12 * (s1 - s2);
f13 = k13 * (s1 - s3);
f23 = k23 * (s2 - s3);
```

Apply:

```c
s1 -= f12 + f13;
s2 += f12 - f23;
s3 += f13 + f23;
```

This naturally creates:

```text
Beating
Double decay
Chorus
Bloom
```

without artificial modulation.

---

# 2. Two-Termination Bridge

Most waveguides:

```text
string
  |
 fixed endpoint
```

Real piano:

```text
string
   |
 bridge
   |
 soundboard
```

Make bridge movable:

```c
typedef struct
{
    float position;
    float velocity;
    float mass;
} BridgeNode;
```

Now energy can flow:

```text
String -> Bridge -> Board
```

instead of disappearing into damping.

---

# 3. Longitudinal String Modes

Real strings vibrate:

```text
Transverse
Longitudinal
```

Longitudinal modes are responsible for:

```text
Attack ping
Metallic shimmer
Concert grand brilliance
```

Additional resonator:

```c
typedef struct
{
    float freq;
    float gain;
    float decay;
} LongitudinalMode;
```

---

Example:

```c
longFreq =
    8.0f *
    fundamental;
```

---

# 4. Note-Specific Inharmonicity

Avoid:

```c
B = 0.0004f;
```

Use:

```c
float pianoB[88];
```

Example:

```c
static const float BTable[88] =
{
    0.00003f,
    0.00004f,
    0.00005f,
    ...
    0.012f
};
```

Treble stiffening becomes immediately realistic.

---

# 5. Duplex Scaling Modes

Each speaking string has two auxiliary sections.

```text
Agraffe ---- speaking length ---- bridge

      |           |
    duplex     duplex
```

Model:

```c
typedef struct
{
    float freqRatio;
    float gain;
    float decay;
} DuplexMode;
```

---

Example:

```c
{
    3.2f,
    0.03f,
    0.25f
}
```

Adds high-frequency sparkle.

---

# 6. Aliquot Resonance

Very important for Blüthner.

Extra undamped string:

```c
String4
```

Not struck.

Excited only via coupling:

```c
aliquot +=
0.002f *
(mainString - aliquot);
```

Produces singing sustain.

---

# 7. Soundboard Radiation Modes

Soundboard vibration is not sound radiation.

Some modes radiate poorly.

Store:

```c
typedef struct
{
    float freq;
    float q;
    float gain;

    float radiation;
} ModalMode;
```

---

Example:

```c
{
    140.0f,
    90.0f,
    1.0f,

    0.2f
}
```

Strong board motion.

Weak acoustic radiation.

---

# 8. Hammer Strike Position

Huge realism booster.

```c
float strikePos;
```

Typical:

```text
Bass    ≈ 1/9
Mid     ≈ 1/8
Treble  ≈ 1/7
```

Partial suppression:

```c
gain =
fabsf(
sinf(
M_PI *
harmonic *
strikePos));
```

This immediately removes "generic string" tone.

---

# 9. Key-Off Resonance

Release generates a transient.

```c
if(noteOff)
{
    inject_noise();
}
```

Filter:

```c
600 Hz
to
4000 Hz
```

Tiny amount.

Big realism gain.

---

# 10. Partial-Specific Decay

Most models:

```c
one decay
```

Real piano:

```text
1st harmonic  15s
2nd harmonic   9s
5th harmonic   2s
10th harmonic  0.5s
```

Store:

```c
float harmonicDecay[32];
```

---

# 11. Pedal Resonance Matrix

Instead of reverb:

```c
float resonance[88];
```

When pedal down:

```c
for(all notes)
{
    resonance[i] +=
    coupling *
    playedNote;
}
```

This creates:

```text
Sympathetic resonance
Pedal cloud
Concert grand depth
```

---

# 12. Soundboard Nonlinearity

Small but important.

```c
y =
x -
0.02f*x*x*x;
```

Applied only after modal summation.

Adds realism at ff and fff.

---

# 13. Cabinet / Rim Modes

The rim contributes low resonances.

Add:

```c
50 Hz
80 Hz
120 Hz
```

long-decay resonators.

---

```c
typedef struct
{
    float freq;
    float q;
    float gain;
} RimMode;
```

---

# 14. Bridge Mobility Curves

Current:

```c
coupling
```

Better:

```c
admittance(f)
```

Store:

```c
float bridgeMobility[1024];
```

Interpolated lookup.

This approximates measured bridge impedance behaviour much more closely.

---

# 15. Partial-Dependent Hammer Excitation

Instead of:

```c
hammerWeight(freq)
```

Store:

```c
float excitation[32];
```

per piano.

Example Steinway:

```c
{
1.00,
0.95,
0.87,
0.78,
0.67,
0.55,
...
}
```

Example Yamaha:

```c
{
1.00,
1.00,
0.95,
0.90,
0.83,
0.72,
...
}
```

Very different attacks.

---

# My Recommended Development Order

```text
1. Three-string coupling
2. Partial-specific decay
3. Strike-position filtering
4. Pedal resonance matrix
5. Duplex scaling
6. Longitudinal modes
7. Bridge mobility curves
8. Radiation efficiency
9. Aliquot resonance
10. Soundboard nonlinearity
```

If you're targeting something in the realm of **Pianoteq, Modartt, Ivory Physical Modelling, or research-grade digital waveguide pianos**, the biggest missing piece from what you've built so far is likely **dynamic three-string/bridge coupling**, because that naturally generates the beating, bloom, and double-decay characteristics that many piano models still fake with additional filters.