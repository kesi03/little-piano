Hysteresis is one of the last pieces that makes the hammer feel like **compressed wool felt** rather than a mathematical spring.

Without hysteresis:

```text
Compression curve
=
Release curve
```

With hysteresis:

```text
Compression force
>
Release force
```

The area between the curves equals energy loss inside the felt.

```text
Force
 ^
 |
 |      compression
 |     /
 |    /
 |   /
 |  /
 | /
 |/____ release
 +------------> compression
```

This is why a piano hammer:

```text
Doesn't bounce perfectly
Has velocity-dependent damping
Produces realistic attack transients
Reduces "plastic" sounding brightness
```

---

# Extend Hammer State

```c
typedef struct
{
    float mass;

    float stiffness;

    float exponent;

    float damping;

    float hysteresis;

    float previousCompression;

} Hammer;
```

---

# Detect Compression Direction

```c
static inline int
is_loading(
    Hammer* hammer,
    float compression)
{
    return
        compression >
        hammer->previousCompression;
}
```

---

# Simple Hysteresis Model

Loading path:

```c
F = k x^p
```

Unloading path:

```c
F = α k x^p
```

where:

```text
α < 1
```

---

Example:

```c
static inline float
felt_force(
    Hammer* hammer,
    float compression)
{
    if(compression <= 0.0f)
        return 0.0f;

    float force =
        hammer->stiffness *
        powf(
            compression,
            hammer->exponent);

    if(!is_loading(
           hammer,
           compression))
    {
        force *=
            (1.0f -
             hammer->hysteresis);
    }

    hammer->previousCompression =
        compression;

    return force;
}
```

---

# Typical Values

Concert grand:

```c
hammer.hysteresis =
    0.15f;
```

New felt:

```c
hammer.hysteresis =
    0.10f;
```

Worn felt:

```c
hammer.hysteresis =
    0.25f;
```

---

# Velocity-Sensitive Hysteresis

Real felt becomes more lossy under larger compression.

```c
static inline float
dynamic_hysteresis(
    float velocity)
{
    return
        0.08f +
        0.25f *
        velocity;
}
```

---

Examples:

```text
pp      0.10
mf      0.18
ff      0.28
fff     0.33
```

---

# Internal Felt State Variable

More realistic.

Treat the felt as two coupled systems:

```text
Elastic component
Viscous component
```

---

```c
typedef struct
{
    float z;
} FeltMemory;
```

---

Update:

```c
static inline float
update_memory(
    FeltMemory* m,
    float compression)
{
    m->z +=
        0.05f *
        (compression - m->z);

    return m->z;
}
```

---

Force:

```c
float internal =
    update_memory(
        &felt->memory,
        compression);

float force =
    k *
    powf(
        compression -
        beta * internal,
        exponent);
```

This creates a genuine hysteresis loop.

---

# Bouc-Wen Style Hysteresis

Widely used in engineering.

Very useful for piano felt.

State variable:

```c
typedef struct
{
    float z;
} BoucWenState;
```

---

Update:

```c
static inline float
bouc_wen_update(
    BoucWenState* s,
    float x,
    float dx)
{
    float A     = 1.0f;
    float beta  = 0.4f;
    float gamma = 0.4f;
    float n     = 2.0f;

    s->z +=
        dx *
        (
            A
            -
            beta *
            fabsf(dx) *
            powf(
                fabsf(s->z),
                n - 1.0f)
            *
            s->z
            -
            gamma *
            dx *
            powf(
                fabsf(s->z),
                n)
        );

    return s->z;
}
```

---

Force:

```c
float force =
    k *
    (
        compression
        +
        alpha *
        state->z
    );
```

Now loading and unloading naturally diverge.

---

# Piano-Oriented Approximation

Much cheaper and sounds surprisingly good.

```c
typedef struct
{
    float compression;

    float memory;

} FeltState;
```

---

Update:

```c
felt->memory =
    0.995f *
    felt->memory +
    0.005f *
    compression;
```

---

Force:

```c
float effectiveCompression =
    compression
    -
    0.35f *
    felt->memory;

float force =
    k *
    powf(
        effectiveCompression,
        exponent);
```

---

# Full Hammer Contact Force

```c
float springForce =
    nonlinear_force(
        compression,
        stiffness,
        exponent);

float hysteresisForce =
    hysteresis_force(
        hammer,
        compression);

float dampingForce =
    damping *
    relativeVelocity;

float totalForce =
    springForce +
    hysteresisForce +
    dampingForce;
```

---

# Research-Grade Hammer Structure

```c
typedef struct
{
    float mass;

    float stiffness;

    float exponent;

    float damping;

    float hysteresis;

    float brightness;

    float wear;

    float memory;

    float previousCompression;

} Hammer;
```

---

# Final Contact Equation

```c
F =
    nonlinear_felt_force
    (
        compression,
        stiffness,
        exponent
    )

    *

    hysteresis_term
    (
        memory,
        compression
    )

    +

    damping_term
    (
        relativeVelocity
    );
```

At this point your hammer model contains:

```text
✓ Nonlinear stiffness
✓ Variable contact time
✓ Velocity-dependent hardness
✓ Felt damping
✓ Hysteresis memory
✓ Hammer wear
✓ Energy loss on release
```

and behaves much closer to a real piano hammer than the simple impulse or linear-spring exciters used in most Karplus-Strong pianos. The next logical step would be implementing **three coupled strings with bridge-mediated energy exchange**, which is where the characteristic two-stage piano decay and beating emerge naturally.