The compact model I gave earlier will eventually blow up or produce non-physical energy because:

```c
effectiveCompression =
    compression -
    0.30f * memory;
```

combined with

```c
force += damping * relativeVelocity;
```

can generate energy instead of dissipating it.

A stable hammer model should satisfy:

```text
1. Force >= 0
2. Contact only during compression
3. Damping always removes energy
4. Hysteresis cannot create energy
5. Stiffness remains bounded
```

# Problem 1: Damping Sign

This is the biggest bug.

Bad:

```c
dampingForce =
    damping *
    relativeVelocity;
```

If:

```c
relativeVelocity > 0
```

you are adding energy.

Instead:

```c
float dampingForce =
    -h->damping *
    relativeVelocity;
```

and clamp:

```c
if(dampingForce < 0.0f)
    dampingForce = 0.0f;
```

Or even better:

```c
float dampingForce =
    h->damping *
    fabsf(relativeVelocity);
```

and add it only while compressing.

---

# Problem 2: Memory Overshoot

Bad:

```c
effectiveCompression =
    compression -
    0.30f * memory;
```

Can become negative.

Instead:

```c
float effectiveCompression =
    compression /
    (
        1.0f +
        0.3f * h->memory
    );
```

This does:

```text
large compression => more stiffness
no sign reversal
always stable
```

---

# Problem 3: Unbounded Stiffness

Bad:

```c
k =
    baseK *
    (1.0f +
     2.5f * velocity);
```

Velocity spikes can explode.

Instead:

```c
float vel =
    fminf(
        strikeVelocity,
        1.0f);
```

```c
k =
    h->stiffness *
    (1.0f +
     1.5f * vel);
```

---

# Problem 4: Unbounded Exponent

Bad:

```c
p =
    baseExponent +
    0.8f * velocity;
```

For large velocities:

```c
powf(x,4.5f)
```

becomes numerically nasty.

Safer:

```c
float p =
    h->exponent +
    0.4f * vel;

p =
    fminf(
        p,
        3.5f);
```

---

# Stable Hysteresis

Instead of:

```c
compression > previousCompression
```

which produces discontinuities:

Use a continuous factor.

```c
float dz =
    compression -
    h->previousCompression;
```

```c
float hysteresis =
    1.0f
    -
    h->hysteresis *
    fmaxf(
        0.0f,
        -dz);
```

This smoothly reduces force only during unloading.

---

# Stable Force Law

```c
static inline float
hammer_force(
    Hammer* h,
    float compression,
    float relativeVelocity,
    float strikeVelocity)
{
    if(compression <= 0.0f)
    {
        h->previousCompression = 0.0f;
        return 0.0f;
    }

    float vel =
        fminf(
            strikeVelocity,
            1.0f);

    h->memory =
        0.995f * h->memory +
        0.005f * compression;

    float k =
        h->stiffness *
        (1.0f +
         1.5f * vel);

    float p =
        h->exponent +
        0.4f * vel;

    if(p > 3.5f)
        p = 3.5f;

    float x =
        compression /
        (
            1.0f +
            0.3f *
            h->memory
        );

    float spring =
        k *
        powf(
            x,
            p);

    float dz =
        compression -
        h->previousCompression;

    float hysteresis =
        1.0f -
        h->hysteresis *
        fmaxf(
            0.0f,
            -dz);

    float damping =
        h->damping *
        fmaxf(
            0.0f,
            relativeVelocity);

    h->previousCompression =
        compression;

    float force =
        hysteresis *
        spring +
        damping;

    if(force < 0.0f)
        force = 0.0f;

    return force;
}
```

---

# Even Better: Kelvin-Voigt Felt

Rather than:

```c
F = kx^p + cv
```

use:

```c
F =
k x^p
+
c x^q dx/dt
```

where damping increases with compression.

```c
float damping =
    c *
    sqrtf(x) *
    relativeVelocity;
```

This naturally shortens contact time at high velocities and is much more physical.

```c
float force =
    spring +
    damping;
```

---

# Recommended Production Version

For a real-time piano:

```c
typedef struct
{
    float stiffness;      // 150k - 250k
    float exponent;       // 2.5 - 3.1
    float damping;        // 10 - 25
    float hysteresis;     // 0.10 - 0.25

    float memory;
    float previousCompression;

} Hammer;
```

Force:

```c
F =
nonlinear_spring
*
hysteresis
+
compression_dependent_damping;
```

Avoid:

```c
negative damping
unbounded exponent
unbounded stiffness
subtractive memory terms
instant hysteresis switching
```

Those are the four most common reasons otherwise good piano hammer models become unstable, noisy, or produce unrealistic "machine-gun" attacks during fast repeated notes.