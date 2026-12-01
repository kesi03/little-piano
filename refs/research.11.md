At this point, the hammer is probably the weakest part of most physical piano models. Real piano hammers exhibit much richer behaviour than:

```c
F = k * powf(x, p);
```

Here are the refinements I'd add next.

---

# 1. Multi-Layer Felt

Real hammers are not homogeneous.

```text
Outer felt
Middle felt
Core felt
Wooden moulding
```

Model this as multiple compression regions.

```c
static inline float
felt_force(
    float x)
{
    if(x < 0.15f)
        return 100000.0f * powf(x, 2.2f);

    if(x < 0.35f)
        return 250000.0f * powf(x, 2.7f);

    return
        600000.0f * powf(x, 3.5f);
}
```

Result:

```text
pp soft
mf moderate
ff very stiff
```

Much more realistic than a single exponent.

---

# 2. Compression-Dependent Hysteresis

Instead of:

```c
hysteresis = 0.20f;
```

Use:

```c
static inline float
hysteresis_factor(
    float compression)
{
    return
        0.05f +
        0.4f * compression;
}
```

Large impacts lose proportionally more energy.

---

# 3. Frequency-Dependent Felt Loss

Felt damps high-frequency vibration more strongly.

```c
float loss(
    float f)
{
    return
        0.001f *
        powf(f, 0.65f);
}
```

Useful for:

```text
more realistic brightness
less metallic ringing
```

---

# 4. Hammer Shank Flexibility

Most models assume:

```text
Rigid hammer
```

Real hammer shanks bend slightly.

Add:

```c
typedef struct
{
    float position;
    float velocity;

} HammerMass;

typedef struct
{
    float position;
    float velocity;

} ShankMass;
```

Connected by:

```c
spring
+
damper
```

Now you have:

```text
Hammer head
↕
Shank
↕
Action
```

This subtly affects attack transients.

---

# 5. Hammer Twist

Real strikes aren't perfectly centred.

```text
Left side hits first
Centre hits first
Right side hits first
```

Add:

```c
float strikeSkew;
```

Example:

```c
-0.2f
```

or

```c
+0.2f
```

which modifies excitation across the three strings.

---

# 6. Felt Recovery

The hammer does not instantly recover.

Add a state variable:

```c
float compressionHistory;
```

Update:

```c
compressionHistory =
0.9995f * compressionHistory +
0.0005f * compression;
```

Modify stiffness:

```c
effectiveK =
baseK *
(1.0f -
0.2f * compressionHistory);
```

This helps repeated-note realism.

---

# 7. Repetition Fatigue

Repeated notes temporarily soften the hammer.

```c
typedef struct
{
    float fatigue;
} HammerState;
```

Update:

```c
fatigue +=
0.1f * strikeEnergy;

fatigue *=
0.9999f;
```

Apply:

```c
k =
baseK *
(1.0f -
0.15f * fatigue);
```

Produces subtle colour changes during trills.

---

# 8. String-Groove Wear

Concert hammers develop grooves.

Add:

```c
float grooveDepth;
```

Modify contact width:

```c
contactWidth =
baseWidth *
(1.0f -
grooveDepth);
```

Deeper grooves:

```text
Brighter tone
More attack
Less warmth
```

---

# 9. Temperature Sensitivity

A lot of sampled pianos miss this.

```c
float temperature;
```

Modify:

```c
k =
baseK *
(1.0f +
0.01f *
(temperature - 20.0f));
```

Even a few percent change is audible.

---

# 10. Humidity Sensitivity

```c
float humidity;
```

Apply:

```c
brightness =
baseBrightness *
(1.0f -
0.003f *
humidity);
```

Useful if you want instrument ageing simulation.

---

# 11. Contact Patch Width

Most models treat the hammer strike as a point.

Instead:

```c
float contactWidth;
```

Excitation per harmonic:

```c
gain =
sinf(
M_PI *
harmonic *
width)
/
(harmonic);
```

This dramatically affects brightness.

---

# 12. Partial-Specific Hammer Excitation

Instead of:

```c
single spectral tilt
```

Store:

```c
typedef struct
{
    float partialGain[32];
} HammerSpectrum;
```

Example Steinway:

```c
static const float gain[16] =
{
    1.0f,
    0.97f,
    0.89f,
    0.81f,
    0.72f,
    0.64f,
    0.57f,
    0.50f,
    0.44f,
    0.39f,
    0.34f,
    0.30f,
    0.27f,
    0.24f,
    0.21f,
    0.18f
};
```

---

# 13. Multi-Point Contact

Real hammer contact occupies a finite length.

Instead of one force:

```c
F
```

Apply:

```c
F1
F2
F3
F4
```

over adjacent string nodes.

```c
string[n-1]
string[n]
string[n+1]
string[n+2]
```

Huge improvement for attack realism.

---

# 14. Hammer Bounce

Low velocities often cause slight secondary contacts.

```c
if(force < threshold)
{
    hammerVelocity *= -0.15f;
}
```

This naturally creates:

```text
soft-note chatter
gentle attack complexity
```

---

# 15. Action Noise Coupling

A large part of realism.

```c
typedef struct
{
    float letOffNoise;
    float jackNoise;
    float keyBedNoise;
} ActionNoise;
```

Triggered by:

```c
velocity
```

and

```c
pedal state
```

---

# Ultimate Hammer Structure

```c
typedef struct
{
    float mass;

    float stiffness;

    float exponent;

    float damping;

    float hysteresis;

    float contactWidth;

    float grooveDepth;

    float wear;

    float fatigue;

    float temperature;

    float humidity;

    float strikeSkew;

    float memory;

    float previousCompression;

} Hammer;
```

If I were prioritising development effort for maximum realism per line of code, I'd implement next:

```text
1. Multi-layer felt
2. Contact width filtering
3. Felt recovery memory
4. Multi-point string contact
5. Shank flexibility
6. Repetition fatigue
7. Groove wear
```

Those additions tend to make a physical piano feel "played" rather than merely "synthesised". They also interact beautifully with the bridge-coupling and 3-string models you've already been building.