Now we're entering the territory of the **Bank/Välimäki/Chaigne-style hammer models**.

The big insight is:

```text
Piano felt is not a spring.
```

It becomes progressively stiffer as compression increases.

Real measurements are often approximated by:

\[
F = kx^p
\]

where:

```text
x = compression
k = stiffness
p = 2.0-4.0
```

instead of:

\[
F=kx
\]

This nonlinearity is responsible for:

```text
Soft notes sounding mellow
Hard notes sounding bright
Reduced contact time at high velocity
Increased high-partial excitation
```

---

# Hammer State

```c
typedef struct
{
    float mass;

    float position;

    float velocity;

    float stiffness;

    float exponent;

    float damping;

} Hammer;
```

---

# Nonlinear Compression Law

Linear spring:

```c
force =
    k * compression;
```

Nonlinear felt:

```c
force =
    k *
    powf(
        compression,
        exponent);
```

---

# Helper

```c
static inline float
felt_force(
    float compression,
    float stiffness,
    float exponent)
{
    if(compression <= 0.0f)
        return 0.0f;

    return
        stiffness *
        powf(
            compression,
            exponent);
}
```

---

# Example Response Curve

```text
Compression    Force
--------------------
0.10           0.003
0.20           0.024
0.30           0.081
0.40           0.192
0.50           0.375
```

using:

```c
exponent = 3.0
```

Notice how stiffness increases rapidly as felt compresses.

---

# Contact Damping

Real hammer felt dissipates energy.

Add:

```c
Fdamping =
    damping *
    compressionVelocity;
```

---

# Total Force

```c
float force =
    felt_force(
        compression,
        hammer->stiffness,
        hammer->exponent);

force +=
    hammer->damping *
    compressionVelocity;
```

---

# Complete Force Model

```c
static inline float
hammer_force(
    Hammer* hammer,
    float compression,
    float compressionVelocity)
{
    if(compression <= 0.0f)
        return 0.0f;

    float springForce =
        hammer->stiffness *
        powf(
            compression,
            hammer->exponent);

    float dampingForce =
        hammer->damping *
        compressionVelocity;

    return
        springForce +
        dampingForce;
}
```

---

# Velocity-Dependent Hardness

Real felt becomes harder when hit harder.

Approximation:

```c
static inline float
effective_exponent(
    Hammer* hammer,
    float strikeVelocity)
{
    return
        hammer->exponent +
        0.75f *
        strikeVelocity;
}
```

---

# Example

```text
pp   exponent 2.4
mf   exponent 2.9
ff   exponent 3.5
fff  exponent 4.0
```

This is one of the main reasons fortissimo tones become brilliant.

---

# Dynamic Stiffness

Alternative:

```c
static inline float
effective_stiffness(
    Hammer* hammer,
    float strikeVelocity)
{
    return
        hammer->stiffness *
        (1.0f +
         3.0f *
         strikeVelocity);
}
```

---

# Research-Grade Hybrid

Both exponent and stiffness change.

```c
k =
    baseK *
    (1.0f +
     2.5f*v);

p =
    baseP +
    0.8f*v;
```

---

# Hammer/String Collision Loop

```c
float compression =
    hammerPos -
    stringPos;

float relativeVelocity =
    hammerVel -
    stringVel;

float force =
    hammer_force(
        hammer,
        compression,
        relativeVelocity);
```

Apply equal and opposite forces:

```c
hammerAcc =
   -force /
    hammerMass;

stringAcc =
    force /
    stringMass;
```

---

# Full Physical Hammer Structure

```c
typedef struct
{
    float mass;

    float stiffness;

    float exponent;

    float damping;

    float brightness;

    float attackNoise;

    float wear;

} Hammer;
```

---

# Hammer Wear Model

Old hammers become grooved and harder.

```c
float k =
    hammer->stiffness *
    (1.0f +
     hammer->wear);

float brightness =
    hammer->brightness *
    (1.0f +
     hammer->wear);
```

Example:

```text
Fresh Steinway = wear 0.0

Concert-used   = wear 0.3

Needling needed = wear 0.6
```

---

# Per-Piano Hammer Presets

```c
Hammer steinway =
{
    0.0095f,
    180000.0f,
    2.8f,
    20.0f,
    1.0f,
    0.03f,
    0.15f
};

Hammer bosendorfer =
{
    0.0105f,
    150000.0f,
    2.6f,
    22.0f,
    0.85f,
    0.02f,
    0.10f
};

Hammer yamaha_c7 =
{
    0.0088f,
    230000.0f,
    3.1f,
    17.0f,
    1.25f,
    0.05f,
    0.25f
};

Hammer fazioli =
{
    0.0092f,
    210000.0f,
    3.0f,
    18.0f,
    1.15f,
    0.03f,
    0.18f
};
```

---

# State-of-the-Art Version

The best architecture for your STK/Karplus piano would be:

```c
Hammer
  -> nonlinear felt compression
  -> dynamic stiffness
  -> dynamic exponent

3 coupled strings
  -> stiff-string dispersion
  -> longitudinal modes

Bridge
  -> note-dependent coupling
  -> velocity-dependent coupling

Soundboard
  -> 50 modal resonators
  -> mode-dependent Q
  -> mode-dependent gain
  -> mode-dependent radiation

Pedal
  -> sympathetic resonance network

Duplex
  -> aliquot/duplex resonators
```

At that point the hammer is no longer just an excitation source. It's a dynamic nonlinear element whose compression curve determines how energy is distributed across the partials, which is one of the strongest cues that tells listeners "this is a piano" rather than a generic waveguide string instrument.