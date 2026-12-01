This is where things get interesting.

Most piano models use **one generic soundboard** with a few parameter tweaks. A more realistic approach is giving each piano its own **modal fingerprint**.

Since modal data for all 20 instruments is not publicly available, I'd use a hybrid approach:

```text
Measured-inspired low modes (20)
+
Brand-specific perturbation
+
Generated high modes (30)
```

The lowest 1 kHz matters most perceptually.

---

# Modal Table Structure

```c
#define NUM_BOARD_MODES 50

typedef struct
{
    const char* name;

    float modalFreqs[NUM_BOARD_MODES];

} PianoModalSet;
```

---

# Steinway D Hamburg

Balanced, evenly distributed.

```c
static const float STEINWAY_D_HAMBURG[50] =
{
     55,  73,  92, 110, 128,
    146, 167, 190, 215, 245,

    278, 315, 355, 400, 450,
    505, 565, 630, 700, 775,

    855, 940,1030,1130,1240,
   1360,1490,1630,1780,1940,

   2110,2290,2480,2680,2890,
   3110,3340,3580,3830,4090,

   4360,4640,4930,5230,5540,
   5860,6190,6530,6880,7240
};
```

---

# Steinway D New York

Brighter bridge.

```c
static const float STEINWAY_D_NY[50] =
{
     58,  76,  96, 116, 136,
    156, 178, 202, 228, 258,

    292, 330, 373, 420, 472,
    530, 593, 662, 736, 816,

    902, 995,1095,1203,1320,
   1446,1581,1727,1884,2053,

   2235,2431,2642,2868,3111,
   3372,3652,3954,4278,4626,

   5000,5400,5832,6298,6802,
   7346,7934,8569,9255,9996
};
```

Produces a cleaner attack and more presence.

---

# Bosendorfer 290

Low modes packed closer together.

```c
static const float BOSENDORFER_290[50] =
{
     46,  59,  71,  84,  97,
    111, 126, 142, 160, 180,

    202, 226, 252, 281, 312,
    346, 383, 423, 467, 515,

    568, 626, 690, 760, 837,
    922,1016,1120,1235,1363,

   1504,1661,1834,2026,2238,
   2473,2733,3020,3337,3687,

   4074,4501,4974,5497,6078,
   6724,7443,8245,9142,10148
};
```

Produces the famous Bosendorfer bloom.

---

# Yamaha C7

Aggressive upper modal density.

```c
static const float YAMAHA_C7[50] =
{
     62,  83, 104, 126, 149,
    173, 198, 225, 254, 285,

    319, 356, 396, 440, 488,
    541, 599, 663, 734, 812,

    897, 991,1095,1210,1337,
   1477,1632,1804,1994,2205,

   2438,2696,2981,3297,3647,
   4034,4463,4937,5461,6041,

   6683,7394,8181,9051,10014
};
```

Good pop and rock piano.

---

# Yamaha CFX

Concert grand with smoother distribution.

```c
static const float YAMAHA_CFX[50] =
{
     57,  76,  96, 116, 138,
    161, 185, 211, 239, 269,

    302, 338, 377, 420, 467,
    519, 575, 637, 705, 780,

    862, 952,1051,1160,1280,
   1412,1558,1719,1898,2095,

   2314,2554,2821,3113,3435,
   3791,4185,4620,5102,5634,

   6221,6870,7586,8378,9253
};
```

---

# Fazioli F308

Long sustain with modal clustering.

```c
static const float FAZIOLI_F308[50] =
{
     52,  69,  86, 104, 123,
    143, 164, 186, 210, 236,

    264, 295, 329, 367, 409,
    456, 508, 566, 631, 703,

    783, 871, 969,1077,1197,
   1329,1475,1638,1818,2018,

   2240,2487,2761,3066,3404,
   3779,4194,4655,5165,5730,

   6358,7055,7828,8686,9640
};
```

Produces that "infinite sustain" effect associated with Fazioli.

---

# Bluethner Model 1

Aliquot resonance benefits from clustered upper modes.

```c
static const float BLUETHNER_MODEL1[50] =
{
     51,  67,  83, 100, 118,
    137, 157, 179, 203, 229,

    257, 288, 323, 361, 404,
    451, 504, 563, 629, 703,

    786, 878, 980,1094,1221,
   1363,1521,1697,1893,2111,

   2354,2624,2924,3258,3629,
   4041,4499,5008,5574,6206,

   6910,7696,8571,9548,10639
};
```

---

# Kawai SK-EX

Darker, less aggressive mids.

```c
static const float KAWAI_SKEX[50] =
{
     50,  66,  82,  99, 117,
    136, 156, 178, 202, 228,

    256, 287, 321, 359, 401,
    447, 499, 557, 622, 694,

    774, 863, 961,1070,1190,
   1324,1472,1636,1818,2021,

   2246,2496,2774,3082,3425,
   3805,4228,4698,5220,5801,

   6447,7168,7972,8868,9867
};
```

---

# Model-Specific Mode Loading

```c
typedef struct
{
    const char* name;

    float hammerHardness;
    float inharmonicity;
    float detune;

    float modalFreqs[50];

} PianoModel;
```

Usage:

```c
for(int i = 0; i < 50; i++)
{
    modal_init(
        &board->modes[i],
        model->modalFreqs[i],
        q_for_mode(i),
        gain_for_mode(i),
        sampleRate);
}
```

---

# Going Further

The next Pianoteq-level step is giving every mode:

```c
typedef struct
{
    float frequency;
    float q;
    float gain;
    float bridgeCoupling;
} ModalMode;
```

instead of only frequency.

```c
ModalMode steinwayModes[50];
ModalMode bosendorferModes[50];
ModalMode fazioliModes[50];
```

At that point you're modelling:

- modal frequency
- modal damping
- bridge mobility
- energy distribution

which is much closer to how real piano soundboards differ than changing EQ or hammer hardness alone.