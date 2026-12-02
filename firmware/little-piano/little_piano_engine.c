/* Little Piano -- non-sampled piano engine.  See little_piano_engine.h.
 *
 * Signal order: hammer -> three strings -> duplex resonance -> sympathetic
 * strings -> soundboard -> cabinet -> pedal/mechanics -> microphones -> room.
 * Everything is fixed memory and audio-flow safe.
 */
#include <stdint.h>
#include "little_piano_engine.h"
#include "vibe_dsp.h"

#define JO_VOICES       32
#define JO_STRINGS      3
#define JO_LINE         4096
#define JO_DUPLEX_MAX   4096
#define JO_REVERB_MAX   4096
#define JO_AP_MAX       640
#define JO_DISP_MAX     6
#define JO_SYM_MODES    88
#define JO_ALIQUOT_MODES 4
#define JO_BODY_PROFILE_MODES 50
#define JO_BODY_MODES   50
#define JO_MIN_NOTE     21
#define JO_LOG2E        1.4426950408889634f
#define JO_PI           3.141592653589793f
#define JO_TWOPI        6.283185307179586f

typedef struct {
  int note, vel, active, released, nstr, len[JO_STRINGS], pos[JO_STRINGS];
  int age, quiet;
  float lp[JO_STRINGS], dec[JO_STRINGS], br[JO_STRINGS], br_tgt[JO_STRINGS];
  float lp_gain[JO_STRINGS], lp_gain_tgt[JO_STRINGS], dc[JO_STRINGS], dc_a[JO_STRINGS], yp[JO_STRINGS];
  float rel_dec[JO_STRINGS], ip_c[JO_STRINGS], ip_x[JO_STRINGS], ip_y[JO_STRINGS];
  float lvl[JO_STRINGS], hit[JO_STRINGS], spread[JO_STRINGS];
  float dp_s[JO_STRINGS][JO_DISP_MAX];
  float dp_a[JO_STRINGS];
  int dp_n[JO_STRINGS];
  float hammer_env, hammer_dec, hammer_a, hammer_lp[4], attack_mix, bridge;
  float pan, drift, variation, damp, rel_s, bridge_norm;
  float hammer_bright, hammer_core, attack_len, attack_lp, attack_lp_a;
  float zone_bass, zone_mid, zone_treble;
  int attack_damp_len;
} jo_voice;

typedef struct {
  float hardness, hammer_noise, hammer_attack, brightness;
  float detune, drift, decay, release;
  float sympathetic, duplex, duplex_ms, dup_fb;
  float soundboard, cabinet, pedal_res;
  float mech_level, key_noise, pedal_noise, damper_noise;
  float mic, ambience, tape, compression, width, inharmonicity, felt;
  float hammer_k, hammer_exp, model_bridge, model_bright, model_hf;
  int body;
} jo_eff;

static jo_voice V[JO_VOICES];
static float LINE[JO_VOICES][JO_STRINGS][JO_LINE];
static little_piano_ctrl CTRL;
static jo_eff E;
static float SR = 48000.0f;
static int SUSTAIN;
static int JO_DIAG = JO_DIAG_ALL;
static vd_noise RNG;

/* Duplex feedback lines, one per output side. */
static float DUP[2][JO_DUPLEX_MAX];
static float DUP_LP[2];
static int DUP_POS;
static int DUP_LEN = 720;

/* Sympathetic strings: a small chromatic bank that rings with the sustain. */
static float SY_Y1[JO_SYM_MODES], SY_Y2[JO_SYM_MODES];
static float SY_A1[JO_SYM_MODES], SY_A2[JO_SYM_MODES], SY_B0[JO_SYM_MODES];
static float SY_PAN[JO_SYM_MODES];
static float SY_DAMP;

/* Aliquot partials: the high, glassy overtones of a struck unison. */
static float AL_Y1[JO_ALIQUOT_MODES], AL_Y2[JO_ALIQUOT_MODES];
static float AL_A1[JO_ALIQUOT_MODES], AL_A2[JO_ALIQUOT_MODES], AL_B0[JO_ALIQUOT_MODES];
static const float AL_HZ[JO_ALIQUOT_MODES] = { 2400.0f, 3100.0f, 3900.0f, 5200.0f };

/* Soundboard: a dense, irregular modal bank from the research notes.  The
 * lowest modes carry most of the energy but are deliberately not spaced
 * harmonically; that irregularity is a large part of the wooden bloom. */
static float BD_Y1[JO_BODY_MODES], BD_Y2[JO_BODY_MODES];
static vd_svf BODY_MID, BODY_PRES, BODY_AIR;
static vd_svf_c BODY_MID_C, BODY_PRES_C, BODY_AIR_C;
static float BODY_LP, BODY_HP_A, BRIGHT_COEF, ATTACK_LP_HZ, DC_A;
static float BD_A1[JO_BODY_MODES], BD_A2[JO_BODY_MODES], BD_B0[JO_BODY_MODES];
static float BD_FREQ[JO_BODY_MODES], BD_CB[JO_BODY_MODES];
static float BD_CM[JO_BODY_MODES], BD_CT[JO_BODY_MODES];
static float BD_PANL[JO_BODY_MODES], BD_PANR[JO_BODY_MODES];

/* Most piano energy comes from the lower modes; the research curve is
 * 1/sqrt(f), which is also close to measured bridge admittance. */
static const float BD_BASE_HZ[JO_BODY_PROFILE_MODES] = {
     55.0f,  73.0f,  92.0f, 110.0f, 128.0f,
    146.0f, 167.0f, 190.0f, 215.0f, 245.0f,
    278.0f, 315.0f, 355.0f, 400.0f, 450.0f,
    505.0f, 565.0f, 630.0f, 700.0f, 775.0f,
    855.0f, 940.0f,1030.0f,1130.0f,1240.0f,
   1360.0f,1490.0f,1630.0f,1780.0f,1940.0f,
   2110.0f,2290.0f,2480.0f,2680.0f,2890.0f,
   3110.0f,3340.0f,3580.0f,3830.0f,4090.0f,
   4360.0f,4640.0f,4930.0f,5230.0f,5540.0f,
   5860.0f,6190.0f,6530.0f,6880.0f,7240.0f
};

static const float BD_STEINWAY_NY_HZ[JO_BODY_PROFILE_MODES] = {
     58.0f,  76.0f,  96.0f, 116.0f, 136.0f,
    156.0f, 178.0f, 202.0f, 228.0f, 258.0f,
    292.0f, 330.0f, 373.0f, 420.0f, 472.0f,
    530.0f, 593.0f, 662.0f, 736.0f, 816.0f,
    902.0f, 995.0f,1095.0f,1203.0f,1320.0f,
   1446.0f,1581.0f,1727.0f,1884.0f,2053.0f,
   2235.0f,2431.0f,2642.0f,2868.0f,3111.0f,
   3372.0f,3652.0f,3954.0f,4278.0f,4626.0f,
   5000.0f,5400.0f,5832.0f,6298.0f,6802.0f,
   7346.0f,7934.0f,8569.0f,9255.0f,9996.0f
};

static const float BD_BOSENDORFER_HZ[JO_BODY_PROFILE_MODES] = {
     46.0f,  59.0f,  71.0f,  84.0f,  97.0f,
    111.0f, 126.0f, 142.0f, 160.0f, 180.0f,
    202.0f, 226.0f, 252.0f, 281.0f, 312.0f,
    346.0f, 383.0f, 423.0f, 467.0f, 515.0f,
    568.0f, 626.0f, 690.0f, 760.0f, 837.0f,
    922.0f,1016.0f,1120.0f,1235.0f,1363.0f,
   1504.0f,1661.0f,1834.0f,2026.0f,2238.0f,
   2473.0f,2733.0f,3020.0f,3337.0f,3687.0f,
   4074.0f,4501.0f,4974.0f,5497.0f,6078.0f,
   6724.0f,7443.0f,8245.0f,9142.0f,10148.0f
};

static const float BD_YAMAHA_CFX_HZ[JO_BODY_PROFILE_MODES] = {
     57.0f,  76.0f,  96.0f, 116.0f, 138.0f,
    161.0f, 185.0f, 211.0f, 239.0f, 269.0f,
    302.0f, 338.0f, 377.0f, 420.0f, 467.0f,
    519.0f, 575.0f, 637.0f, 705.0f, 780.0f,
    862.0f, 952.0f,1051.0f,1160.0f,1280.0f,
   1412.0f,1558.0f,1719.0f,1898.0f,2095.0f,
   2314.0f,2554.0f,2821.0f,3113.0f,3435.0f,
   3791.0f,4185.0f,4620.0f,5102.0f,5634.0f,
   6221.0f,6870.0f,7586.0f,8378.0f,9253.0f,
  10044.0f,10896.0f,11784.0f,12712.0f,13684.0f
};

static const float BD_YAMAHA_C7_HZ[JO_BODY_PROFILE_MODES] = {
     62.0f,  83.0f, 104.0f, 126.0f, 149.0f,
    173.0f, 198.0f, 225.0f, 254.0f, 285.0f,
    319.0f, 356.0f, 396.0f, 440.0f, 488.0f,
    541.0f, 599.0f, 663.0f, 734.0f, 812.0f,
    897.0f, 991.0f,1095.0f,1210.0f,1337.0f,
   1477.0f,1632.0f,1804.0f,1994.0f,2205.0f,
   2438.0f,2696.0f,2981.0f,3297.0f,3647.0f,
   4034.0f,4463.0f,4937.0f,5461.0f,6041.0f,
   6683.0f,7394.0f,8181.0f,9051.0f,10014.0f,
  11077.0f,12253.0f,13552.0f,14991.0f,16583.0f
};

static const float BD_FAZIOLI_HZ[JO_BODY_PROFILE_MODES] = {
     52.0f,  69.0f,  86.0f, 104.0f, 123.0f,
    143.0f, 164.0f, 186.0f, 210.0f, 236.0f,
    264.0f, 295.0f, 329.0f, 367.0f, 409.0f,
    456.0f, 508.0f, 566.0f, 631.0f, 703.0f,
    783.0f, 871.0f, 969.0f,1077.0f,1197.0f,
   1329.0f,1475.0f,1638.0f,1818.0f,2018.0f,
   2240.0f,2487.0f,2761.0f,3066.0f,3404.0f,
   3779.0f,4194.0f,4655.0f,5165.0f,5730.0f,
   6358.0f,7055.0f,7828.0f,8686.0f,9640.0f,
  10699.0f,11876.0f,13180.0f,14627.0f,16233.0f
};

static const float BD_BLUETHNER_HZ[JO_BODY_PROFILE_MODES] = {
     51.0f,  67.0f,  83.0f, 100.0f, 118.0f,
    137.0f, 157.0f, 179.0f, 203.0f, 229.0f,
    257.0f, 288.0f, 323.0f, 361.0f, 404.0f,
    451.0f, 504.0f, 563.0f, 629.0f, 703.0f,
    786.0f, 878.0f, 980.0f,1094.0f,1221.0f,
   1363.0f,1521.0f,1697.0f,1893.0f,2111.0f,
   2354.0f,2624.0f,2924.0f,3258.0f,3629.0f,
   4041.0f,4499.0f,5008.0f,5574.0f,6206.0f,
   6910.0f,7696.0f,8571.0f,9548.0f,10639.0f,
  11852.0f,13204.0f,14712.0f,16392.0f,18263.0f
};

static const float BD_KAWAI_HZ[JO_BODY_PROFILE_MODES] = {
     50.0f,  66.0f,  82.0f,  99.0f, 117.0f,
    136.0f, 156.0f, 178.0f, 202.0f, 228.0f,
    256.0f, 287.0f, 321.0f, 359.0f, 401.0f,
    447.0f, 499.0f, 557.0f, 622.0f, 694.0f,
    774.0f, 863.0f, 961.0f,1070.0f,1190.0f,
   1324.0f,1472.0f,1636.0f,1818.0f,2021.0f,
   2246.0f,2496.0f,2774.0f,3082.0f,3425.0f,
   3805.0f,4228.0f,4698.0f,5220.0f,5801.0f,
   6447.0f,7168.0f,7972.0f,8868.0f,9867.0f,
  10973.0f,12205.0f,13573.0f,15094.0f,16787.0f
};

const little_piano_model JO_MODELS[JO_MODEL_COUNT] = {
  /* name                       K    exp  inh  det  brg  brt   Q   dup  res   hf  scale  modes */
  { "Steinway D Hamburg",      1.00f,1.00f,1.00f,0.35f,1.00f,1.00f,1.00f,0.80f,1.00f,1.00f,1.00f, BD_BASE_HZ },
  { "Steinway D New York",     1.10f,1.05f,1.05f,0.40f,1.05f,1.12f,1.00f,0.85f,1.00f,1.10f,1.00f, BD_STEINWAY_NY_HZ },
  { "Steinway B",              0.95f,1.00f,0.95f,0.30f,1.00f,0.95f,1.05f,0.75f,1.05f,0.95f,1.05f, 0 },
  { "Steinway O",              0.90f,0.95f,0.90f,0.25f,0.95f,0.90f,1.10f,0.65f,1.05f,0.90f,1.12f, 0 },
  { "Bosendorfer 290",         0.85f,0.90f,0.85f,0.20f,1.15f,0.80f,1.20f,0.60f,1.30f,0.80f,1.00f, BD_BOSENDORFER_HZ },
  { "Bosendorfer 225",         0.88f,0.92f,0.88f,0.22f,1.10f,0.82f,1.15f,0.65f,1.20f,0.82f,1.03f, 0 },
  { "Yamaha CFX",              1.20f,1.10f,1.15f,0.45f,1.10f,1.25f,0.95f,1.00f,0.95f,1.25f,1.00f, BD_YAMAHA_CFX_HZ },
  { "Yamaha C7",               1.30f,1.15f,1.20f,0.50f,1.15f,1.35f,0.90f,1.05f,0.90f,1.35f,1.00f, BD_YAMAHA_C7_HZ },
  { "Yamaha S6X",              1.15f,1.05f,1.05f,0.40f,1.05f,1.15f,1.00f,0.90f,1.00f,1.15f,1.04f, 0 },
  { "Yamaha U3",               1.20f,1.10f,1.10f,0.50f,0.90f,1.20f,0.85f,0.25f,0.80f,1.25f,1.18f, 0 },
  { "Fazioli F308",            1.15f,1.10f,1.10f,0.30f,1.05f,1.10f,1.15f,1.20f,1.15f,1.15f,1.00f, BD_FAZIOLI_HZ },
  { "Fazioli F278",            1.10f,1.05f,1.05f,0.28f,1.05f,1.08f,1.10f,1.10f,1.10f,1.10f,1.02f, 0 },
  { "Bechstein D282",          1.00f,1.00f,1.02f,0.22f,1.00f,1.15f,1.10f,0.95f,1.00f,1.10f,1.01f, 0 },
  { "Bechstein C234",          0.95f,0.98f,0.95f,0.20f,0.98f,1.05f,1.10f,0.90f,1.00f,1.00f,1.07f, 0 },
  { "Bluethner Model 1",       0.90f,0.95f,0.92f,0.25f,0.95f,0.95f,1.20f,1.40f,1.10f,0.95f,1.00f, BD_BLUETHNER_HZ },
  { "Mason Hamlin CC",         1.00f,1.00f,1.00f,0.35f,1.10f,0.90f,1.25f,0.80f,1.20f,0.90f,1.03f, 0 },
  { "Kawai SK-EX",             0.98f,0.98f,0.98f,0.30f,1.00f,0.92f,1.15f,0.90f,1.10f,0.95f,1.00f, BD_KAWAI_HZ },
  { "Baldwin SD10",            1.05f,1.00f,1.00f,0.35f,1.05f,1.00f,1.15f,0.85f,1.10f,1.00f,1.02f, 0 },
  { "Petrof P284",             0.85f,0.90f,0.88f,0.25f,0.95f,0.85f,1.20f,0.70f,1.15f,0.85f,1.02f, 0 },
  { "Grotrian Concert Royal",  0.95f,0.98f,0.95f,0.30f,1.00f,0.95f,1.18f,0.95f,1.10f,0.95f,1.02f, 0 }
};

/* Model selection is published by the control flow and consumed by audio. */
static volatile int MODEL_SEL;
static int MODEL_APPLIED;

/* Virtual microphones. */
static vd_svf MIC[2];
static vd_svf_c MIC_C[2];
static float HP_LP[2], HP2_LP[2], HP3_LP[2], HP_A, MIC_PRESENCE, MIC_DRIVE, MIC_ROOM, MIC_WIDTH, MIC_LOW;
static float COMP_ENV;

/* Mechanics and a fixed Schroeder-style room. */
static float MECH_ENV[5], MECH_DEC[5], MECH_HP;
static float RV[2][4][JO_REVERB_MAX], RV_F[2][4];
static int RV_P[2][4], RV_LEN2[2][4];
static float RV_AP[2][2][JO_AP_MAX], RV_AP_G;
static int RV_AP_P[2][2], RV_AP_LEN[2][2];
static float RV_FB, RV_MIX;

static float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
static float noise(void) { return vd_noise_next(&RNG); }

static float mode_jitter(int mode, uint32_t salt)
{
  uint32_t x = (uint32_t)(mode + 1) * 0x9E3779B9u ^ salt;
  x ^= x >> 16;
  x *= 0x7FEB352Du;
  x ^= x >> 15;
  x *= 0x846CA68Bu;
  x ^= x >> 16;
  return (float)(x >> 8) * (2.0f / 16777215.0f) - 1.0f;
}

static float lerp(float a, float b, float t)
{
  t = clamp01(t);
  return a + (b - a) * t;
}

/* Continuous 0..1 ramp; used to crossfade the three felt zones. */
static float smoothstep(float a, float b, float x)
{
  float t = clamp01((x - a) / (b - a));
  return t * t * (3.0f - 2.0f * t);
}

static float cents_ratio(float cents) { return vd_exp2(cents * (1.0f / 1200.0f)); }

/* The SDK's vd_sin() is deliberately cheap and too coarse for delay-line
 * tuning: at a 4 kHz pole its quarter-turn companion is several percent off.
 * String coefficients use this 11th-order sine on a wrapped [-pi,pi] range. */
static float jo_sin_t(float ph)
{
  float x, x2;
  ph -= (float)(int)ph;
  if (ph < 0.0f) ph += 1.0f;
  if (ph > 0.5f) ph -= 1.0f;
  x = ph * JO_TWOPI;
  x2 = x * x;
  return x * (1.0f + x2 * (-0.16666667f + x2 * (0.0083333333f
        + x2 * (-0.00019841270f + x2 * (0.0000027557319f
        + x2 * -0.000000025052108f)))));
}

static float jo_cos_t(float ph) { return jo_sin_t(ph + 0.25f); }

/* Exact coefficient for a first-order allpass whose phase delay at wt (in
 * turns/sample) is d samples.  The familiar (1-d)/(1+d) is only its
 * low-frequency limit; near C8 that approximation costs several cents. */
static float ip_coef(float wt, float d)
{
  float sw = jo_sin_t(wt);
  float sd = jo_sin_t(d * wt);
  float den = jo_sin_t((1.0f + d) * wt);
  if (vd_absf(den) < 1.0e-6f) return (1.0f - d) / (1.0f + d);
  return (sw - sd) / den;
}

static void resonator(float *y1, float *y2, float a1, float a2, float b0, float in)
{
  float y = b0 * in + a1 * *y1 + a2 * *y2;
  if (vd_absf(y) < 1.0e-10f) y = 0.0f;
  *y2 = *y1;
  *y1 = y;
}

/* Base soundboard Q curve from the research: 40 in the bass, 60 through the
 * low mids, 80 in the presence range, then 50 again in the air. */
static float body_q(float f)
{
  if (f < 200.0f) return 40.0f;
  if (f < 800.0f) return 40.0f + 20.0f * (f - 200.0f) * (1.0f / 600.0f);
  if (f < 2500.0f) return 60.0f + 20.0f * (f - 800.0f) * (1.0f / 1700.0f);
  if (f < 6000.0f) return 80.0f - 30.0f * (f - 2500.0f) * (1.0f / 3500.0f);
  return 50.0f;
}

static void mode_coef(float *a1, float *a2, float *b0, float hz, float q, float gain)
{
  float r = 1.0f - 3.14159265f * hz / (q * SR);
  /* Low soundboard modes need a long ring.  The old 0.9999 ceiling clipped
   * every bass mode to Q ~ 40 at 44.1/48 kHz; this leaves real headroom. */
  if (r > 0.99998f) r = 0.99998f;
  if (r < 0.90f) r = 0.90f;
  *a1 = 2.0f * r * vd_sin(hz / SR + 0.25f);
  *a2 = -r * r;
  *b0 = (1.0f - r) * gain;
}

/* atan with range reduction: |q|>1 via the reciprocal, then q>tan(pi/8) via
 * the half-angle identity, then a 5-term series on |q|<=0.4142. */
static float atan_full(float q)
{
  float sgn = 1.0f, off = 0.0f, mul = 1.0f, q2;
  if (q < 0.0f) { q = -q; sgn = -1.0f; }
  if (q > 1.0f) { q = 1.0f / q; off = JO_PI * 0.5f; mul = -1.0f; }
  if (q > 0.41421356f) {
    q = (1.0f - q) / (1.0f + q);
    off += mul * JO_PI * 0.25f;
    mul = -mul;
  }
  q2 = q * q;
  q = q * (1.0f + q2 * (-0.33333333f + q2 * (0.2f
        + q2 * (-0.14285714f + q2 * 0.11111111f))));
  return sgn * (off + mul * q);
}

/* No vd_atan2 in the SDK; this covers both quadrants well enough for delays. */
static float arg_approx(float re, float im)
{
  if (re > 0.0f) return atan_full(im / re);
  if (re < 0.0f) return (im >= 0.0f ? JO_PI : -JO_PI) + atan_full(im / re);
  return im >= 0.0f ? JO_PI * 0.5f : -JO_PI * 0.5f;
}

/* Phase delay (samples) of H(z) = (1-p)/(1-p z^-1) at w rad/sample. */
static float lp_delay(float p, float w)
{
  float turns = w / JO_TWOPI;
  float c = jo_cos_t(turns), s = jo_sin_t(turns);
  return atan_full(p * s / (1.0f - p * c)) / w;
}

/* One-pole loss filter g*(1-p)/(1-p z^-1) with per-pass gain G0 at w0 and Gh
 * at wh.  The pole is capped: with unity DC gain a one-pole can only lose so
 * much at w0, and g must stay <= 1 or the loop is unstable (this is the job
 * the old comp_b did). */
static void loss_filter(float G0, float Gh, float w0, float wh, float *g, float *p)
{
  float c0 = jo_cos_t(w0 / JO_TWOPI), ch = jo_cos_t(wh / JO_TWOPI);
  float R = (G0 / Gh) * (G0 / Gh), x, pp, pmax, a, q;
  if (R < 1.0001f) { *p = 0.0f; *g = vd_minf(G0, 0.99999f); return; }
  x  = vd_maxf((R * c0 - ch) / (R - 1.0f), 1.0f);
  pp = x - vd_sqrt(x * x - 1.0f);
  a = 1.0f - G0 * G0;
  q = 1.0f - G0 * G0 * c0;
  pmax = a > 1.0e-7f ? a / (q + vd_sqrt(vd_maxf(q * q - a * a, 0.0f))) : 0.0f;
  if (pp > pmax) pp = pmax;
  *p = pp;
  *g = vd_minf(G0 * vd_sqrt(1.0f - 2.0f * pp * c0 + pp * pp) / (1.0f - pp),
               0.99999f);
}

/* Phase delay (samples) of A(z) = (a + z^-1)/(1 + a z^-1) at w rad/sample.
 * a < 0 gives a delay that falls with frequency, which is what stiffness needs. */
static float ap1_delay(float a, float w)
{
  float turns = w / JO_TWOPI;
  float c = jo_cos_t(turns), s = jo_sin_t(turns);
  return (arg_approx(a + c, s) - arg_approx(1.0f + a * c, a * s)) / w;
}

/* Choose a cascade whose phase-delay slope approximates stiff-string dispersion. */
static int disp_design(float need, float w0, float wK, float budget, float *a_out)
{
  int m, it;
  float a = 0.0f;
  *a_out = 0.0f;
  if (need < 0.002f || budget < 0.3f) return 0;
  for (m = 1; m <= JO_DISP_MAX; m++) {
    float lo = -0.97f, hi = 0.0f;
    for (it = 0; it < 22; it++) {
      float mid = 0.5f * (lo + hi);
      float drop = (float)m * (ap1_delay(mid, w0) - ap1_delay(mid, wK));
      if (drop > need) lo = mid; else hi = mid;
    }
    a = 0.5f * (lo + hi);
    if (a >= -0.80f) break;
  }
  if (m > JO_DISP_MAX) m = JO_DISP_MAX;
  while ((float)m * ap1_delay(a, w0) > budget && a < -0.01f) a *= 0.9f;
  *a_out = a;
  return m;
}

/* Circular raised-cosine pulse, centred at d = 0. */
static float hpulse(float d, float len, float width)
{
  float u;
  if (d >  0.5f * len) d -= len;
  if (d < -0.5f * len) d += len;
  u = vd_absf(d) / (0.5f * width);
  return u < 1.0f ? 0.5f * (1.0f + vd_sin(0.5f * u + 0.25f)) : 0.0f;
}

/* Schroeder allpass for the ambience wet sum; two in series per side take the
 * metallic edge off the four combs. */
static float wet_allpass(float *buf, int *pos, int len, float g, float x)
{
  int p = *pos;
  float w = buf[p], y = g * x + w;
  buf[p] = x - g * y;
  if (++p >= len) p = 0;
  *pos = p;
  return y;
}

static void compute_eff(void)
{
  float ch = clamp01(CTRL.character) - 0.5f;
  int body = (int)(CTRL.body + 0.5f);
  if (body < 0) body = 0;
  if (body > 6) body = 6;

  E.hardness = clamp01(CTRL.hardness + 0.58f * ch);
  E.hammer_noise = clamp01(CTRL.hammer_noise + 0.22f * ch);
  E.hammer_attack = clamp01(CTRL.hammer_attack + 0.35f * ch);
  E.brightness = clamp01(CTRL.brightness + 0.46f * ch);
  E.detune = vd_clamp(CTRL.detune + 0.15f * ch, 0.0f, 4.0f);
  E.drift = clamp01(CTRL.drift);
  E.decay = clamp01(CTRL.decay);
  E.release = clamp01(CTRL.release);
  E.sympathetic = clamp01(CTRL.sympathetic + 0.55f * ch);
  E.duplex = clamp01(CTRL.duplex + 0.38f * ch);
  E.duplex_ms = vd_clamp(CTRL.duplex_ms, 6.0f, 25.0f);
  E.soundboard = clamp01(CTRL.soundboard + 0.15f * ch);
  E.cabinet = clamp01(CTRL.cabinet);
  E.pedal_res = clamp01(CTRL.pedal_res);
  E.mech_level = clamp01(CTRL.mech_level);
  E.key_noise = clamp01(CTRL.key_noise);
  E.pedal_noise = clamp01(CTRL.pedal_noise);
  E.damper_noise = clamp01(CTRL.damper_noise);
  E.mic = vd_clamp(CTRL.mic + 1.35f * ch, 0.0f, 4.0f);
  E.ambience = clamp01(CTRL.ambience + 0.18f * ch);
  E.tape = clamp01(CTRL.tape + 0.12f * ch);
  E.compression = clamp01(CTRL.compression + 0.40f * ch);
  E.width = vd_clamp(CTRL.width, 0.0f, 1.4f);
  E.inharmonicity = clamp01(CTRL.inharmonicity);
  E.felt = clamp01(CTRL.felt);
  E.body = body;

  /* The model's voicing is baked into the preset controls by
   * little_piano_model_voice(), so the Editor sliders show it.  Only the
   * physical fingerprint (hammer law, bridge, board, radiation) stays here. */
  {
    const little_piano_model *M = &JO_MODELS[MODEL_APPLIED];
    E.hammer_k = M->hammer_k;
    E.hammer_exp = M->hammer_exp;
    E.model_bridge = M->bridge;
    E.model_bright = M->bright;
    E.model_hf = M->hf;
  }

  if (body == 1) {              /* upright */
    E.brightness = clamp01(E.brightness - 0.09f);
    E.soundboard = clamp01(E.soundboard + 0.08f);
    E.detune += 0.10f;
  } else if (body == 2) {       /* tack piano */
    E.brightness = clamp01(E.brightness + 0.12f);
    E.hammer_noise = clamp01(E.hammer_noise + 0.10f);
    E.soundboard = clamp01(E.soundboard + 0.16f);
  } else if (body == 3) {       /* saloon piano */
    E.detune += 0.55f;
    E.duplex = clamp01(E.duplex + 0.15f);
    E.brightness = clamp01(E.brightness - 0.05f);
  } else if (body == 4) {       /* honky-tonk */
    E.detune += 1.25f;
    E.inharmonicity = clamp01(E.inharmonicity + 0.35f);
  } else if (body == 5) {       /* felt piano */
    E.felt = 1.0f;
  } else if (body == 6) {       /* tape piano */
    E.tape = 1.0f;
    E.mic = vd_clamp(E.mic, 2.5f, 4.0f);
  }

  if (E.felt > 0.0f) {
    E.brightness = clamp01(E.brightness - 0.45f * E.felt);
    E.hammer_noise = clamp01(E.hammer_noise - 0.55f * E.felt);
    E.sympathetic = clamp01(E.sympathetic - 0.25f * E.felt);
  }
  /* Keep the duplex a colour, not a second instrument. */
  E.dup_fb = 0.06f + 0.20f * E.duplex;
}

static void compute_block_coeffs(void)
{
  static const float LOWS[5] = { 11000.0f, 9500.0f, 8500.0f, 6500.0f, 9000.0f };
  static const float HIGHS[5] = { 32.0f, 40.0f, 48.0f, 28.0f, 48.0f };
  static const float PRES[5] = { 0.08f, 0.18f, 0.14f, 0.05f, 0.14f };
  static const float DRIVE[5] = { 0.02f, 0.04f, 0.09f, 0.22f, 0.04f };
  static const float ROOM[5] = { 0.01f, 0.06f, 0.09f, 0.02f, 0.42f };
  static const float WIDTH[5] = { 0.85f, 0.68f, 1.05f, 0.0f, 1.25f };
  int i, k, m, index = (int)E.mic;
  float t = E.mic - (float)index, low, high;
  if (index >= 4) { index = 4; t = 0.0f; }
  if (index < 0) { index = 0; t = 0.0f; }

  low = lerp(LOWS[index], LOWS[index < 4 ? index + 1 : 4], t);
  high = lerp(HIGHS[index], HIGHS[index < 4 ? index + 1 : 4], t);
  MIC_PRESENCE = lerp(PRES[index], PRES[index < 4 ? index + 1 : 4], t);
  MIC_DRIVE = lerp(DRIVE[index], DRIVE[index < 4 ? index + 1 : 4], t);
  MIC_ROOM = lerp(ROOM[index], ROOM[index < 4 ? index + 1 : 4], t);
  MIC_WIDTH = lerp(WIDTH[index], WIDTH[index < 4 ? index + 1 : 4], t) * E.width;
  MIC_LOW = low;

  if (E.tape > 0.0f) {
    MIC_LOW = low * (1.0f - 0.52f * E.tape);
    MIC_DRIVE += 0.30f * E.tape;
    MIC_ROOM += 0.10f * E.tape;
    MIC_WIDTH = lerp(MIC_WIDTH, 0.75f, 0.35f * E.tape);
  }
  if (MIC_LOW < 900.0f) MIC_LOW = 900.0f;
  if (MIC_LOW > 20000.0f) MIC_LOW = 20000.0f;
  if (high < 20.0f) high = 20.0f;
  HP_A = 1.0f - vd_coef(1.0f / (JO_TWOPI * high), SR);
  /* Split the string bus at a low corner so the board still sees the
   * fundamental; the old 70 Hz split removed exactly the energy the low modes
   * need. */
  BODY_HP_A = 1.0f - vd_coef(1.0f / (JO_TWOPI * 32.0f), SR);
  BRIGHT_COEF = 1.0f - vd_coef(0.045f, SR);
  /* Sub-audio DC stopper; with b <= 1 the loop gain stays <= 1 everywhere. */
  DC_A = 1.0f - vd_coef(1.0f / (JO_TWOPI * 0.5f), SR);
  /* Felt absorbs the first high-frequency edge while the string settles. */
  ATTACK_LP_HZ = 2000.0f + 300.0f * E.soundboard - 300.0f * E.felt;
  if (ATTACK_LP_HZ < 1500.0f) ATTACK_LP_HZ = 1500.0f;
  if (ATTACK_LP_HZ > 3200.0f) ATTACK_LP_HZ = 3200.0f;
  vd_svf_set(&MIC_C[0], MIC_LOW, 0.707f, SR);
  vd_svf_set(&MIC_C[1], MIC_LOW, 0.707f, SR);
  /* Broad soundboard presence: the wooden midrange, not a 1 kHz peak. */
  vd_svf_set(&BODY_MID_C, 430.0f, 0.70f, SR);
  vd_svf_set(&BODY_PRES_C, 2200.0f, 0.75f, SR);
  /* Broad cabinet-air resonance: the sparse modal bank cannot fill every
   * third-octave by itself, and a real board/cabinet has a broad low body
   * mode under the individual plate modes.  It sits below the lowest note
   * (C3 / 131 Hz) so it adds weight without boosting the fundamental. */
  vd_svf_set(&BODY_AIR_C, 74.0f, 0.62f, SR);

  DUP_LEN = (int)(SR * E.duplex_ms * 0.001f);
  if (DUP_LEN < 64) DUP_LEN = 64;
  if (DUP_LEN > JO_DUPLEX_MAX - 2) DUP_LEN = JO_DUPLEX_MAX - 2;

  for (i = 0; i < JO_SYM_MODES; i++) {
    float hz  = vd_mtof(JO_MIN_NOTE + i);
    float t60 = (1.0f + 3.0f * E.sympathetic) * vd_exp2(-(float)i / 40.0f) + 0.3f;
    float r   = vd_exp2(-9.966f / (t60 * SR));
    if (r > 0.99995f) r = 0.99995f;
    SY_A1[i] = 2.0f * r * jo_cos_t(hz / SR);
    SY_A2[i] = -r * r;
    SY_B0[i] = (1.0f - r) * 1.4f;
    SY_PAN[i] = (float)(i - 44) * 0.007f;
  }
  SY_DAMP = vd_exp2(-9.966f / (0.20f * SR));  /* pedal up: dampers fall in ~0.2 s */

  /* Soundboard bank with deterministic frequency and Q variation.  Coupling
   * remains register-dependent so each bridge region drives matching modes. */
  {
    const little_piano_model *M = &JO_MODELS[MODEL_APPLIED];
    float body_scale = 1.0f;
    if (E.body == 1) body_scale = 1.06f;        /* upright box */
    else if (E.body == 2) body_scale = 1.12f;   /* tack */
    else if (E.body == 3) body_scale = 0.97f;   /* saloon */
    else if (E.body == 5) body_scale = 0.94f;   /* felt */
    for (m = 0; m < JO_BODY_MODES; m++) {
      float hz = M->modes ? M->modes[m] : BD_BASE_HZ[m] * M->freq_scale;
      float q, gain, tilt, mn;
      hz *= body_scale * (1.0f + 0.08f * mode_jitter(m, 0xA341316Cu));
      if (hz > 0.44f * SR) hz = 0.44f * SR;
      if (hz < 30.0f) hz = 30.0f;
      BD_FREQ[m] = hz;

      q = body_q(hz) * M->q;
      q *= 1.0f + 0.25f * mode_jitter(m, 0xC8013EA4u);
      q *= 1.0f + 0.20f * E.cabinet;
      q = vd_clamp(q, 18.0f, 160.0f);

      /* Bridge admittance falls with frequency, but brightness and model
       * radiation tilt the presence range rather than the whole bank. */
      gain = 1.0f / vd_sqrt(hz);
      tilt = clamp01((hz - 240.0f) * (1.0f / 5200.0f));
      gain *= 1.0f + (0.50f * E.brightness + 0.35f * (M->bright - 1.0f)) * tilt;
      gain *= 1.0f - 0.40f * E.felt * tilt;
      if (hz < 150.0f) gain *= 0.78f + 0.45f * E.pedal_res;
      if (hz < 120.0f) gain *= 0.72f + 0.60f * E.cabinet;
      mode_coef(&BD_A1[m], &BD_A2[m], &BD_B0[m], hz, q, gain);

      /* Register coupling.  A mode's centre note follows its frequency, so a
       * 55 Hz board mode belongs to the bass bridge and a 5 kHz one to the
       * treble.  Three smooth Gaussians avoid a hard crossover. */
      mn = 69.0f + 12.0f * vd_log2(hz * (1.0f / 440.0f));
      BD_CB[m] = 1.0f / (1.0f + (mn - 38.0f) * (mn - 38.0f) * (1.0f / 196.0f));
      BD_CM[m] = 1.0f / (1.0f + (mn - 63.0f) * (mn - 63.0f) * (1.0f / 240.0f));
      BD_CT[m] = 1.0f / (1.0f + (mn - 90.0f) * (mn - 90.0f) * (1.0f / 256.0f));
      {
        float pan = ((float)(m % 7) - 3.0f) * 0.095f;
        BD_PANL[m] = 0.70f - pan;
        BD_PANR[m] = 0.70f + pan;
      }
    }
  }

  /* Aliquot modes ring briefly on attacks and with the duplex colour. */
  for (m = 0; m < JO_ALIQUOT_MODES; m++)
    mode_coef(&AL_A1[m], &AL_A2[m], &AL_B0[m], AL_HZ[m],
              10.0f + 8.0f * E.duplex, 0.12f + 0.24f * E.duplex);

  RV_FB = 0.48f + 0.16f * clamp01(E.ambience + MIC_ROOM);
  RV_MIX = 0.06f + 0.30f * clamp01(E.ambience + MIC_ROOM);
  {
    static const int base[4] = { 1423, 1571, 1697, 1867 };
    for (i = 0; i < 4; i++) {
      float scaled = (float)base[i] * SR / 44100.0f;
      int len = (int)scaled;
      if (len > JO_REVERB_MAX - 2) len = JO_REVERB_MAX - 2;
      if (len < 32) len = 32;
      RV_LEN2[0][i] = len;
      len += 23 + 7 * i;                 /* decorrelate the right channel */
      if (len > JO_REVERB_MAX - 2) len = JO_REVERB_MAX - 2;
      RV_LEN2[1][i] = len;
    }
    for (i = 0; i < 2; i++) {
      static const int base[2] = { 157, 317 };
      for (k = 0; k < 2; k++) {
        int len = (int)((float)base[k] * SR / 44100.0f);
        if (i) len += 13 + 5 * k;
        if (len > JO_AP_MAX - 2) len = JO_AP_MAX - 2;
        if (len < 32) len = 32;
        RV_AP_LEN[i][k] = len;
      }
    }
    RV_AP_G = 0.50f;
  }
}

void little_piano_init(float sr)
{
  int i, v, s, k, c;
  SR = sr > 1000.0f ? sr : 48000.0f;
  RNG.s = 0x4A6F61A7u;
  for (i = 0; i < JO_CTRL_COUNT; i++) { /* nothing: CTRL is set by main */ }
  CTRL.character = 0.32f;
  CTRL.hardness = 0.32f;
  CTRL.hammer_noise = 0.18f;
  CTRL.hammer_attack = 0.70f;
  CTRL.brightness = 0.52f;
  CTRL.detune = 1.0f;
  CTRL.drift = 0.55f;
  CTRL.decay = 0.62f;
  CTRL.release = 0.70f;
  CTRL.sympathetic = 0.50f;
  CTRL.duplex = 0.34f;
  CTRL.duplex_ms = 14.0f;
  CTRL.soundboard = 0.55f;
  CTRL.cabinet = 0.35f;
  CTRL.pedal_res = 0.45f;
  CTRL.mech_level = 0.12f;
  CTRL.key_noise = 0.50f;
  CTRL.pedal_noise = 0.45f;
  CTRL.damper_noise = 0.38f;
  CTRL.mic = 1.0f;
  CTRL.ambience = 0.16f;
  CTRL.tape = 0.0f;
  CTRL.compression = 0.20f;
  CTRL.width = 0.85f;
  CTRL.inharmonicity = 0.18f;
  CTRL.body = 0.0f;
  CTRL.felt = 0.0f;
  compute_eff();
  for (i = 0; i < 5; i++) MECH_DEC[i] = vd_exp2(-JO_LOG2E / (0.035f * SR));
  for (v = 0; v < JO_VOICES; v++) {
    V[v].note = -1;
    V[v].active = 0;
    V[v].nstr = JO_STRINGS;
    V[v].bridge = 0.0f;
    V[v].age = v;
    V[v].hammer_bright = 0.0f;
    V[v].hammer_core = 0.0f;
    V[v].attack_mix = 0.0f;
    V[v].attack_len = 0.0f;
    V[v].attack_lp = 0.0f;
    V[v].attack_lp_a = 0.0f;
    V[v].attack_damp_len = 1;
    for (s = 0; s < JO_STRINGS; s++) {
      V[v].len[s] = 512;
      V[v].pos[s] = 0;
      V[v].lp[s] = 0.0f;
      V[v].lp_gain[s] = 1.0f;
      V[v].lp_gain_tgt[s] = 1.0f;
      V[v].dc[s] = 0.0f;
      V[v].dc_a[s] = DC_A;
      V[v].yp[s] = 0.0f;
      V[v].lp[s] = 0.0f;
      V[v].lp_gain[s] = 1.0f;
      V[v].lp_gain_tgt[s] = 1.0f;
      V[v].br[s] = 0.85f;
      V[v].br_tgt[s] = 0.85f;
      V[v].dec[s] = 0.99f;
      V[v].rel_dec[s] = 1.0f;
      V[v].ip_c[s] = 0.0f;
      V[v].ip_x[s] = 0.0f;
      V[v].ip_y[s] = 0.0f;
      V[v].dec[s] = 0.99f;
      V[v].br[s] = 0.85f;
      V[v].br_tgt[s] = 0.85f;
      V[v].lvl[s] = 1.0f;
      V[v].hit[s] = 0.13f;
      V[v].spread[s] = 0.10f;
      for (k = 0; k < JO_DISP_MAX; k++) V[v].dp_s[s][k] = 0.0f;
      V[v].dp_a[s] = 0.0f;
      V[v].dp_n[s] = 0;
    }
  }
  for (v = 0; v < 2; v++) {
    HP_LP[v] = 0.0f;
    HP2_LP[v] = 0.0f;
    HP3_LP[v] = 0.0f;
    DUP_LP[v] = 0.0f;
    for (k = 0; k < 4; k++) RV_F[v][k] = 0.0f;
  }
  DUP_POS = 0;
  for (c = 0; c < 2; c++) {
    for (k = 0; k < 4; k++) RV_P[c][k] = 0;
    for (k = 0; k < 2; k++) RV_AP_P[c][k] = 0;
  }
  COMP_ENV = 1.0f;
  SUSTAIN = 0;
  __atomic_store_n(&JO_DIAG, JO_DIAG_ALL, __ATOMIC_RELEASE);
  compute_block_coeffs();
  little_piano_reset();
}

void little_piano_reset(void)
{
  int v, s, i, c, k;
  for (v = 0; v < JO_VOICES; v++) {
    V[v].active = 0;
    V[v].released = 0;
    V[v].quiet = 0;
    V[v].nstr = JO_STRINGS;
    V[v].bridge = 0.0f;
    V[v].note = -1;
    V[v].hammer_env = 0.0f;
    V[v].hammer_a = 0.0f;
    for (k = 0; k < 4; k++) V[v].hammer_lp[k] = 0.0f;
    V[v].hammer_bright = 0.0f;
    V[v].hammer_core = 0.0f;
    V[v].attack_mix = 0.0f;
    V[v].attack_len = 0.0f;
    V[v].attack_lp = 0.0f;
    V[v].attack_lp_a = 0.0f;
    V[v].attack_damp_len = 1;
    V[v].damp = 1.0f;
    V[v].rel_s = 0.0f;
    V[v].bridge_norm = 1.0f;
    for (s = 0; s < JO_STRINGS; s++) {
      for (i = 0; i < JO_LINE; i++) LINE[v][s][i] = 0.0f;
      V[v].dc[s] = 0.0f;
      V[v].dc_a[s] = DC_A;
      V[v].yp[s] = 0.0f;
      V[v].lp[s] = 0.0f;
      V[v].lp_gain[s] = 1.0f;
      V[v].lp_gain_tgt[s] = 1.0f;
      V[v].br[s] = 0.85f;
      V[v].br_tgt[s] = 0.85f;
      V[v].dec[s] = 0.99f;
      V[v].rel_dec[s] = 1.0f;
      V[v].ip_c[s] = 0.0f;
      V[v].ip_x[s] = 0.0f;
      V[v].ip_y[s] = 0.0f;
      for (k = 0; k < JO_DISP_MAX; k++) V[v].dp_s[s][k] = 0.0f;
      V[v].dp_a[s] = 0.0f;
      V[v].dp_n[s] = 0;
    }
  }
  for (i = 0; i < 2; i++)
    for (k = 0; k < JO_DUPLEX_MAX; k++) DUP[i][k] = 0.0f;
  for (c = 0; c < 2; c++)
    for (k = 0; k < 4; k++)
      for (i = 0; i < JO_REVERB_MAX; i++) RV[c][k][i] = 0.0f;
  for (i = 0; i < JO_SYM_MODES; i++) { SY_Y1[i] = 0.0f; SY_Y2[i] = 0.0f; }
  for (i = 0; i < JO_ALIQUOT_MODES; i++) { AL_Y1[i] = 0.0f; AL_Y2[i] = 0.0f; }
  for (i = 0; i < JO_BODY_MODES; i++) { BD_Y1[i] = 0.0f; BD_Y2[i] = 0.0f; }
  BODY_LP = 0.0f;
  BODY_MID.ic1 = 0.0f; BODY_MID.ic2 = 0.0f;
  BODY_MID_C.k = 0.0f; BODY_MID_C.a1 = 0.0f;
  BODY_MID_C.a2 = 0.0f; BODY_MID_C.a3 = 0.0f;
  BODY_PRES.ic1 = 0.0f; BODY_PRES.ic2 = 0.0f;
  BODY_PRES_C.k = 0.0f; BODY_PRES_C.a1 = 0.0f;
  BODY_PRES_C.a2 = 0.0f; BODY_PRES_C.a3 = 0.0f;
  BODY_AIR.ic1 = 0.0f; BODY_AIR.ic2 = 0.0f;
  BODY_AIR_C.k = 0.0f; BODY_AIR_C.a1 = 0.0f;
  BODY_AIR_C.a2 = 0.0f; BODY_AIR_C.a3 = 0.0f;
  for (i = 0; i < 5; i++) MECH_ENV[i] = 0.0f;
  for (i = 0; i < 2; i++) {
    MIC[i].ic1 = 0.0f; MIC[i].ic2 = 0.0f;
    MIC_C[i].k = 0.0f; MIC_C[i].a1 = 0.0f; MIC_C[i].a2 = 0.0f; MIC_C[i].a3 = 0.0f;
    HP_LP[i] = 0.0f;
    HP2_LP[i] = 0.0f;
    HP3_LP[i] = 0.0f;
  }
  DUP_POS = 0;
  for (c = 0; c < 2; c++) {
    for (k = 0; k < 4; k++) RV_P[c][k] = 0;
    for (k = 0; k < 2; k++) RV_AP_P[c][k] = 0;
  }
  for (c = 0; c < 2; c++)
    for (k = 0; k < 2; k++)
      for (i = 0; i < JO_AP_MAX; i++) RV_AP[c][k][i] = 0.0f;
  COMP_ENV = 1.0f;
}

void little_piano_set_ctrl(const little_piano_ctrl *c)
{
  int sel;
  if (!c) return;
  sel = __atomic_load_n(&MODEL_SEL, __ATOMIC_ACQUIRE);
  if (sel < 0) sel = 0;
  if (sel >= JO_MODEL_COUNT) sel = JO_MODEL_COUNT - 1;
  if (sel != MODEL_APPLIED) {
    int i, s;
    MODEL_APPLIED = sel;
    /* Swapping a board fingerprint under ringing strings would step the
     * timbre; let the current notes fall away over 55 ms instead. */
    for (i = 0; i < JO_VOICES; i++) {
      if (!V[i].active || V[i].released) continue;
      V[i].released = 1;
      V[i].rel_s = 0.055f;
      for (s = 0; s < V[i].nstr; s++)
        V[i].rel_dec[s] = vd_exp2(-JO_LOG2E * ((float)V[i].len[s] / SR) / 0.055f);
    }
  }
  CTRL = *c;
  compute_eff();
}

void little_piano_set_model(int model)
{
  if (model < 0) model = 0;
  if (model >= JO_MODEL_COUNT) model = JO_MODEL_COUNT - 1;
  __atomic_store_n(&MODEL_SEL, model, __ATOMIC_RELEASE);
}

int little_piano_model_index(void)
{
  int m = __atomic_load_n(&MODEL_SEL, __ATOMIC_ACQUIRE);
  if (m < 0) m = 0;
  if (m >= JO_MODEL_COUNT) m = JO_MODEL_COUNT - 1;
  return m;
}

const char *little_piano_model_name(int model)
{
  if (model < 0) model = 0;
  if (model >= JO_MODEL_COUNT) model = JO_MODEL_COUNT - 1;
  return JO_MODELS[model].name;
}

void little_piano_model_voice(int model, little_piano_ctrl *c)
{
  const little_piano_model *M;
  if (!c) return;
  if (model < 0) model = 0;
  if (model >= JO_MODEL_COUNT) model = JO_MODEL_COUNT - 1;
  M = &JO_MODELS[model];
  /* These are the values that used to be hidden multipliers in compute_eff().
   * Baking them into the controls makes the model visible in the Editor and
   * lets a preset keep (and save) the instrument it was voiced with. */
  c->hardness = clamp01(c->hardness * (0.60f + 0.40f * M->hammer_k));
  c->hammer_noise = clamp01(c->hammer_noise * (0.80f + 0.20f * M->hammer_k));
  c->brightness = clamp01(c->brightness * (0.78f + 0.22f * M->bright));
  c->detune = vd_clamp(c->detune * (M->detune * (1.0f / 0.35f)), 0.0f, 4.0f);
  c->inharmonicity = clamp01(c->inharmonicity * (0.55f + 0.45f * M->inharm));
  c->duplex = clamp01(c->duplex + 0.45f * (M->duplex - 1.0f));
  c->sympathetic = clamp01(c->sympathetic + 0.35f * (M->resonance - 1.0f));
  c->pedal_res = clamp01(c->pedal_res + 0.20f * (M->resonance - 1.0f));
}

void little_piano_model_shift(int from, int to, little_piano_ctrl *c)
{
  const little_piano_model *A, *B;
  float r;
  if (!c) return;
  if (from < 0) from = 0;
  if (from >= JO_MODEL_COUNT) from = JO_MODEL_COUNT - 1;
  if (to < 0) to = 0;
  if (to >= JO_MODEL_COUNT) to = JO_MODEL_COUNT - 1;
  A = &JO_MODELS[from];
  B = &JO_MODELS[to];
  /* Move the controls by B/A, so edits made on top of the old model stay put.
   * Multiplicative voicings shift by ratio; additive ones by difference. */
  r = (0.60f + 0.40f * B->hammer_k) / (0.60f + 0.40f * A->hammer_k);
  c->hardness = clamp01(c->hardness * r);
  r = (0.80f + 0.20f * B->hammer_k) / (0.80f + 0.20f * A->hammer_k);
  c->hammer_noise = clamp01(c->hammer_noise * r);
  r = (0.78f + 0.22f * B->bright) / (0.78f + 0.22f * A->bright);
  c->brightness = clamp01(c->brightness * r);
  c->detune = vd_clamp(c->detune * (B->detune / A->detune), 0.0f, 4.0f);
  r = (0.55f + 0.45f * B->inharm) / (0.55f + 0.45f * A->inharm);
  c->inharmonicity = clamp01(c->inharmonicity * r);
  c->duplex = clamp01(c->duplex + 0.45f * (B->duplex - A->duplex));
  c->sympathetic = clamp01(c->sympathetic + 0.35f * (B->resonance - A->resonance));
  c->pedal_res = clamp01(c->pedal_res + 0.20f * (B->resonance - A->resonance));
}

void little_piano_set_diag(int mask)
{
  __atomic_store_n(&JO_DIAG, mask & JO_DIAG_ALL, __ATOMIC_RELEASE);
}

void little_piano_set_sustain(int on)
{
  int i;
  on = on ? 1 : 0;
  if (on && !SUSTAIN) {
    MECH_ENV[JO_MECH_PEDAL_DOWN] = 0.05f * E.mech_level * E.pedal_noise * 0.9f;
    MECH_ENV[JO_MECH_DAMPER_LIFT] = 0.05f * E.mech_level * E.damper_noise * 0.6f;
    for (i = 0; i < JO_BODY_MODES; i++) BD_Y1[i] += 0.0015f * E.pedal_res * BD_CB[i];
  } else if (!on && SUSTAIN) {
    MECH_ENV[JO_MECH_PEDAL_UP] = 0.05f * E.mech_level * E.pedal_noise * 0.7f;
    for (i = 0; i < JO_VOICES; i++)
      if (V[i].active && V[i].released) {
        int s;
        float rel = 0.06f + 0.55f * (1.0f - E.release);
        if (V[i].note >= 90) rel *= 4.0f;
        V[i].rel_s = rel;
        for (s = 0; s < V[i].nstr; s++)
          V[i].rel_dec[s] = vd_exp2(-JO_LOG2E * ((float)V[i].len[s] / SR) / rel);
      }
  }
  SUSTAIN = on;
}

static void mechanic(int kind, float amp)
{
  if (kind < 0 || kind > JO_MECH_DAMPER_LIFT) return;
  amp *= 0.05f * E.mech_level;   /* mech_level 0.12 -> roughly -40 dB */
  if (amp > MECH_ENV[kind]) MECH_ENV[kind] = amp;
}

void little_piano_note_on(int note, int vel)
{
  int v = -1, s, i, k;
  int oldest = -1, oldest_rel = -1;
  float vel0, amp, strike, cents0, stretch, mean, fc_s, fc_a, sv, ds;
  float attack_s, t60;
  float press, soft, mid, core, eff_hard, zone_bright, zone_noise;

  if (vel <= 0) { little_piano_note_off(note); return; }
  note = vd_clamp(note, JO_MIN_NOTE, 108);
  for (i = 0; i < JO_VOICES; i++) {
    if (!V[i].active) { v = i; break; }
    if (oldest < 0 || V[i].age > V[oldest].age) oldest = i;
    if (V[i].released && (oldest_rel < 0 || V[i].age > V[oldest_rel].age))
      oldest_rel = i;
  }
  if (v < 0) v = oldest_rel >= 0 ? oldest_rel : (oldest < 0 ? 0 : oldest);

  vel0 = vd_clamp((float)vel * (1.0f / 127.0f), 0.0f, 1.0f);
  V[v].note = note;
  V[v].vel = vel;
  V[v].active = 1;
  V[v].released = 0;
  V[v].age = 0;
  V[v].quiet = 0;
  V[v].damp = 1.0f;
  V[v].rel_s = 0.0f;
  V[v].pan = vd_clamp((float)(note - 60) / 34.0f, -1.0f, 1.0f);
  V[v].drift = (((float)(vd_rand() & 1023u)) * (2.0f / 1023.0f) - 1.0f) * 0.5f * E.drift;
  V[v].variation = ((float)(vd_rand() & 1023u)) * (2.0f / 1023.0f) - 1.0f;
  {
    /* Which part of the bridge this note energises.  Crossfades stop register
     * changes from sounding like a switch. */
    float zn = (float)(note - JO_MIN_NOTE) * (1.0f / 87.0f);
    V[v].zone_bass = 1.0f - smoothstep(0.16f, 0.42f, zn);
    V[v].zone_treble = smoothstep(0.54f, 0.84f, zn);
    V[v].zone_mid = clamp01(1.0f - V[v].zone_bass - V[v].zone_treble);
  }

  /* Compressible felt.  A soft blow only deforms the outer felt; a hard blow
   * pushes through it into the denser core.  The exponent gives pp a round,
   * dark attack while ff becomes bright and more percussive.  Smooth crossfades
   * keep the transition continuous, and felt piano presets delay core contact. */
  press = vd_pow(vel0, 2.2f * E.hammer_exp) * (0.70f + 0.60f * E.hardness)
          * (1.0f - 0.40f * E.felt);
  soft = 1.0f - smoothstep(0.12f, 0.45f, press);
  core = smoothstep(0.55f, 1.05f, press);
  mid = clamp01(1.0f - soft - core);
  zone_bright = 0.06f * soft + 0.26f * mid + 0.60f * core;
  zone_noise = 0.20f * soft + 0.45f * mid + 0.80f * core;
  eff_hard = clamp01(E.hardness + 0.25f * (zone_bright - 0.26f));
  V[v].hammer_bright = zone_bright;
  V[v].hammer_core = core;

  /* A narrower contact pulse carries less area; make up level at the string. */
  amp = (0.072f + 0.032f * E.felt) * vd_pow(vel0, 1.25f);
  /* Bass hammers sit near 1/8 of the string, treble hammers closer to 1/14.
   * Moving the strike point is what suppresses the right upper partials; a
   * narrow pulse alone would excite all of them. */
  strike = 0.125f - 0.055f * clamp01(((float)note - 36.0f) / 48.0f)
           - 0.010f * eff_hard;
  V[v].nstr = note <= 36 ? 1 : (note <= 52 ? 2 : 3);
  {
    float dn = (float)(note - 60);
    float k = dn > 0.0f ? 0.0125f : -0.0060f;
    stretch = k * dn * dn * (0.5f + 2.5f * E.inharmonicity);
  }
  cents0 = V[v].drift + stretch;
  attack_s = (0.007f - 0.003f * E.hammer_attack)
             * (1.0f + 0.35f * soft - 0.18f * core);
  if (attack_s < 0.0028f) attack_s = 0.0028f;
  V[v].hammer_dec = vd_exp2(-JO_LOG2E / (attack_s * SR));
  V[v].hammer_env = vel0 * (0.025f + 0.30f * E.hammer_noise * zone_noise
                            * (0.30f + 0.70f * eff_hard))
                    * (0.20f + 0.80f * vel0);
  V[v].hammer_env *= (1.0f - 0.35f * E.felt);
  {
    float hz = 260.0f + 1100.0f * zone_bright + 300.0f * E.hardness;
    hz *= 0.45f + 0.55f * clamp01((float)(note - JO_MIN_NOTE) * (1.0f / 40.0f));
    if (hz > 2200.0f) hz = 2200.0f;
    V[v].hammer_a = 1.0f - vd_coef(1.0f / (JO_TWOPI * hz), SR);
  }
  for (i = 0; i < 4; i++) V[v].hammer_lp[i] = 0.0f;
  V[v].attack_lp = 0.0f;
  /* A measured piano hammer loads the string over a few milliseconds.  The
   * old 0.6 ms ramp made every note start like a pluck; this longer, felt-
   * dependent rise keeps the strike but lets the tone bloom into the body. */
  V[v].attack_len = (0.0018f + 0.0014f * soft - 0.0007f * core) * SR;
  if (V[v].attack_len < 1.0f) V[v].attack_len = 1.0f;
  /* Damping is how the hammer leaves the string: the felt keeps a hand on the
   * upper partials for a few tens of milliseconds, then opens into the ringing
   * tone.  Even a hard blow gets a short, physical contact loss. */
  V[v].attack_mix = clamp01(0.04f + 0.16f * soft + 0.05f * mid + 0.08f * E.felt);
  V[v].attack_damp_len = (int)((0.008f + 0.018f * soft + 0.006f * mid
                               + 0.012f * E.felt) * SR);
  if (V[v].attack_damp_len < 1) V[v].attack_damp_len = 1;
  {
    float damp_hz = vd_clamp(ATTACK_LP_HZ + 300.0f * soft - 400.0f * core,
                             1400.0f, 4000.0f);
    V[v].attack_lp_a = 1.0f - vd_coef(1.0f / (JO_TWOPI * damp_hz), SR);
  }

  /* T60, not a per-loop coefficient.  The old exp(-1/(ds*SR)) was applied
   * once per string period, so bass notes rang for minutes.  This is a
   * realistic 25 s at A0 falling to a few seconds in the treble, then scaled
   * by the player's Decay control and the existing voicing modifiers. */
  t60 = 32.0f * vd_exp2(-(float)(note - JO_MIN_NOTE) / 36.0f);
  t60 *= 0.24f + 0.90f * E.decay;
  t60 *= 0.92f + 0.08f * V[v].variation;
  if (E.felt > 0.0f) t60 *= 1.0f - 0.62f * E.felt;
  if (E.body == 1) t60 *= 0.72f;
  else if (E.body == 2) t60 *= 0.44f;
  else if (E.body == 3) t60 *= 0.84f;
  else if (E.body == 4) t60 *= 0.88f;
  if (t60 < 0.20f) t60 = 0.20f;
  /* Bridge coupling: the in-phase unison component dies in a few seconds,
   * leaving the longer aftersound of the out-of-phase strings.  Keep it gentle
   * enough that the fundamental still rings instead of being eaten per pass.
   * Model multiplier moves the bridge toward the bass-heavy boards. */
  V[v].bridge = vd_clamp(2.3f * E.model_bridge / (4.0f * vd_mtof(note)),
                         0.0002f, 0.0150f);
  /* Loss-filter corners: the frequency where T60 has halved twice (T60/(1+(f/fc)^2)).
   * Brightness moves it between about 1.2 and 2.5 kHz; bass strings damp
   * their upper partials harder than the treble strings. */
  {
    float reg = vd_pow(vd_mtof(note) * (1.0f / 261.63f), 0.75f);
    if (reg < 0.15f) reg = 0.15f;
    if (reg > 1.0f) reg = 1.0f;
    fc_s = (1200.0f + 1300.0f * E.brightness)
           * (0.90f + 0.10f * E.model_hf) * reg;
  }
  fc_a = fc_s * (1.5f + 0.6f * V[v].hammer_bright);
  /* The bridge sees the speaking-length fundamental, not the detuned last
   * unison.  This one transform sets both the force pickup and the amount of
   * common motion shared between the strings of the unison. */
  V[v].bridge_norm = 1.0f / vd_maxf(JO_TWOPI * vd_maxf(vd_mtof(note), 300.0f) / SR,
                                    0.001f);

  for (s = 0; s < V[v].nstr; s++) {
    float cents, hz, target, line_target, apd = 0.0f, fdS = 0.0f;
    float w0, B, D, ps, pa, gs, ga, da = 0.0f;
    int dm = 0;
    int len;
    /* The notes stay about -1 / 0 / +1 cents, but each string is a slightly
     * different physical object: level, hammer spot, contact patch and decay. */
    sv = (float)(s - 1);
    cents = cents0 + sv * E.detune * (1.0f + 0.08f * V[v].variation);
    hz = vd_mtof(note) * cents_ratio(cents);
    target = SR / hz;
    if (target > (float)(JO_LINE - 2)) target = (float)(JO_LINE - 2);
    /* C8 is just over 10 samples at 44.1 kHz; the old 12-sample floor made
     * the top octave hopelessly flat.  Six samples leaves room for stretch. */
    if (target < 6.0f) target = 6.0f;

    /* Stiffness: B follows a register curve, scaled by the Inharmonicity control
     * (the default 0.18 gives roughly the physical curve). */
    B = 0.0002f * vd_exp2((float)(note - 60) / 10.0f);
    if (B < 0.00015f) B = 0.00015f;
    B *= 0.25f + 3.2f * E.inharmonicity;
    if (B > 0.02f) B = 0.02f;

    /* Loss filter from a T60 curve. */
    w0 = JO_TWOPI * hz / SR;
    ds = t60 * (1.0f + 0.030f * sv + 0.012f * V[v].variation);
    if (ds < 0.15f) ds = 0.15f;
    {
      float Tp = 1.0f / hz;
      float fh = vd_maxf(4000.0f, 4.0f * hz), wh, G0, Gs, Ga;
      if (fh > 0.45f * SR) fh = 0.45f * SR;
      wh = JO_TWOPI * fh / SR;
      G0 = vd_exp2(-9.966f * Tp / ds);
      Gs = vd_exp2(-9.966f * Tp * (1.0f + (fh / fc_s) * (fh / fc_s)) / ds);
      Ga = vd_exp2(-9.966f * Tp * (1.0f + (fh / fc_a) * (fh / fc_a)) / ds);
      loss_filter(G0, Gs, w0, wh, &gs, &ps);
      loss_filter(G0, Ga, w0, wh, &ga, &pa);
    }
    fdS = lp_delay(ps, w0);

    /* Dispersion cascade: put partial K at K*f0*sqrt(1+B*K^2). */
    {
      float tau0 = SR / hz, sB, fK, wK, need, budget;
      int K = (int)(2500.0f / hz), Kmax = (int)(0.40f * SR / (1.15f * hz));
      if (K > Kmax) K = Kmax;
      if (K > 32) K = 32;
      if (K < 2) K = 2;
      sB = vd_sqrt(1.0f + B * (float)(K * K));
      fK = (float)K * hz * sB;
      wK = JO_TWOPI * fK / SR;
      /* Include the loss filter's own delay slope in the target. */
      need = tau0 * (1.0f - 1.0f / sB) + lp_delay(ps, wK) - lp_delay(ps, w0);
      budget = target - fdS - 7.0f;
      dm = disp_design(need, w0, wK, budget, &da);
      apd = dm > 0 ? (float)dm * ap1_delay(da, w0) : 0.0f;
    }
    V[v].dp_n[s] = dm;
    V[v].dp_a[s] = da;
    for (k = 0; k < JO_DISP_MAX; k++) V[v].dp_s[s][k] = 0.0f;
    line_target = target - apd - fdS;
    if (line_target > (float)(JO_LINE - 2)) line_target = (float)(JO_LINE - 2);
    if (line_target < 6.0f) line_target = 6.0f;
    len = (int)(line_target - 0.5f);
    D = line_target - (float)len;          /* 0.5 .. 1.5 samples */
    V[v].len[s] = len;
    V[v].pos[s] = 0;
    V[v].ip_c[s] = ip_coef(hz / SR, D);
    V[v].ip_x[s] = 0.0f;
    V[v].ip_y[s] = 0.0f;
    V[v].lp[s] = 0.0f;
    V[v].dc[s] = 0.0f;
    V[v].dc_a[s] = DC_A;
    V[v].yp[s] = 0.0f;
    V[v].lp_gain[s] = ga;  V[v].lp_gain_tgt[s] = gs;
    V[v].br[s]      = pa;  V[v].br_tgt[s]      = ps;
    V[v].dec[s]     = 1.0f;
    V[v].lvl[s] = 0.86f + 0.07f * (float)s + 0.04f * V[v].variation * sv;
    V[v].hit[s] = strike * (1.0f + 0.05f * sv + 0.02f * V[v].variation);
    {
      /* Hammer/string contact is short, but not a click.  The old 0.6-3.6 ms
       * raised cosine was a quarter of a period wide at C3 and nulled the
       * upper partials; an 8% pulse over-brightened the treble.  This sits in
       * between: enough h8-h12 to sound struck, still weighted to the low
       * partials. */
      float tc = (0.00040f + 0.00150f * vd_exp2(-(float)(note - JO_MIN_NOTE) / 30.0f))
                 * (1.25f - 0.45f * vel0);
      float w = tc * SR;
      if (w > 0.18f * (float)len) w = 0.18f * (float)len;
      if (w < 2.0f) w = 2.0f;
      V[v].spread[s] = w;
    }

    /* Two pulses at the strike point create the string's characteristic comb. */
    mean = 0.0f;
    {
      float sep    = V[v].hit[s] * (float)len;
      float c1     = 0.25f * (float)len;   /* only sets phase */
      float norm_h = 1.0f / vd_maxf(2.0f * jo_sin_t(0.5f * V[v].hit[s]), 0.1f);
      for (i = 0; i < len; i++) {
        float g = hpulse((float)i - c1, (float)len, V[v].spread[s])
                - hpulse((float)i - (c1 + sep), (float)len, V[v].spread[s]);
        LINE[v][s][i] = g * norm_h * amp * V[v].lvl[s] * (1.0f + 0.03f * noise());
        mean += LINE[v][s][i];
      }
    }
    mean /= (float)len;
    for (i = 0; i < len; i++) LINE[v][s][i] -= mean;
    for (i = len; i < JO_LINE; i += 64) LINE[v][s][i] = 0.0f;
  }
  /* The hammer also kicks the board through the pin block.  A short modal
   * impulse gives the attack a wooden body without changing the strings'
   * damping, pitch or long decay.  Inject it only into the modes this note's
   * bridge region actually drives. */
  {
    float wood = 0.000035f * vd_pow(vel0, 1.35f)
                 * (0.55f + 0.45f * E.soundboard)
                 * (0.70f + 0.30f * E.cabinet)
                 * (0.80f + 0.20f * E.model_bridge);
    for (i = 0; i < JO_BODY_MODES; i++) {
      float c = V[v].zone_bass * BD_CB[i] + V[v].zone_mid * BD_CM[i]
                + V[v].zone_treble * BD_CT[i];
      float w = vd_sqrt(55.0f / BD_FREQ[i]);
      BD_Y1[i] += wood * c * w;
    }
  }
  mechanic(JO_MECH_KEY_DOWN, E.key_noise * vel0 * 0.30f);
}

void little_piano_note_off(int note)
{
  int i, any = 0;
  float rel;
  for (i = 0; i < JO_VOICES; i++) {
    if (!V[i].active || V[i].note != note || V[i].released) continue;
    V[i].released = 1;
    any = 1;
    if (!SUSTAIN) {
      int ns;
      rel = 0.05f + 0.60f * E.release;
      rel *= 1.0f - 0.45f * ((float)note / 127.0f);
      /* No dampers above F#6: let those strings ring instead of clamping
       * their release to the lower-register damper time. */
      if (note >= 90) rel *= 4.0f;
      if (rel < 0.03f) rel = 0.03f;
      V[i].rel_s = rel;
      for (ns = 0; ns < V[i].nstr; ns++)
        V[i].rel_dec[ns] = vd_exp2(-JO_LOG2E * ((float)V[i].len[ns] / SR) / rel);
    }
  }
  if (any) mechanic(JO_MECH_KEY_UP, E.key_noise * 0.34f);
}

void little_piano_all_off(void)
{
  int i, s;
  float rel;
  for (i = 0; i < JO_VOICES; i++) {
    if (!V[i].active) continue;
    rel = V[i].note >= 90 ? 0.14f : 0.035f;
    V[i].released = 1;
    V[i].rel_s = rel;
    for (s = 0; s < V[i].nstr; s++)
      V[i].rel_dec[s] = vd_exp2(-JO_LOG2E * ((float)V[i].len[s] / SR) / rel);
  }
  for (i = 0; i < 5; i++) MECH_ENV[i] = 0.0f;
}

int little_piano_voices(void)
{
  int i, n = 0;
  for (i = 0; i < JO_VOICES; i++) if (V[i].active) n++;
  return n;
}

void little_piano_render(float *out_l, float *out_r, int n, const little_piano_ctrl *c)
{
  float comp_coef = 1.0f - vd_coef(0.025f, SR);
  int i, v, s;
  int diag = __atomic_load_n(&JO_DIAG, __ATOMIC_ACQUIRE);

  if (!out_l || !out_r || n <= 0) return;
  if (c) little_piano_set_ctrl(c);
  compute_block_coeffs();

  for (i = 0; i < n; i++) {
    float bus = 0.0f, raw_l = 0.0f, raw_r = 0.0f;
    float sym_l = 0.0f, sym_r = 0.0f;
    float body_l = 0.0f, body_r = 0.0f, mid_body = 0.0f, pres_body = 0.0f;
    float hi_trans = 0.0f, aliquot = 0.0f, hammer_bus = 0.0f;
    float bf_bass = 0.0f, bf_mid = 0.0f, bf_treble = 0.0f;
    float dup_l, dup_r, dry_l, dry_r, l, r;
    float click, mech;
    int j, h;

    for (v = 0; v < JO_VOICES; v++) {
      float vs = 0.0f, vf = 0.0f, y3[JO_STRINGS], avg = 0.0f;
      int ns, nstr;
      if (!V[v].active) continue;
      V[v].age++;
      nstr = V[v].nstr > 0 && V[v].nstr <= JO_STRINGS ? V[v].nstr : JO_STRINGS;
      /* Read every unison first: bridge coupling needs the common motion. */
      for (s = 0; s < nstr; s++) {
        float a = LINE[v][s][V[v].pos[s]];
        float yy = V[v].ip_c[s] * (a - V[v].ip_y[s]) + V[v].ip_x[s];
        V[v].ip_x[s] = a;
        V[v].ip_y[s] = yy;
        y3[s] = yy;
        avg += yy;
      }
      avg *= 1.0f / (float)nstr;
      for (s = 0; s < nstr; s++) {
        int pos = V[v].pos[s], next = pos + 1;
        float y = y3[s], yc, lp, renew, pole;
        if (next >= V[v].len[s]) next = 0;
        /* The three strings meet at one bridge pin.  A small share of the
         * common motion is exchanged before the loop filter, the signal-space
         * equivalent of displacement continuity and the shared hammer shank. */
        yc = y + V[v].bridge * 0.18f * (avg - y);
        pole = V[v].br[s] + (V[v].br_tgt[s] - V[v].br[s]) * BRIGHT_COEF;
        V[v].br[s] = pole;
        V[v].lp_gain[s] += (V[v].lp_gain_tgt[s] - V[v].lp_gain[s]) * BRIGHT_COEF;
        lp = V[v].lp[s] + (1.0f - pole) * (yc - V[v].lp[s]);
        V[v].lp[s] = lp;
        renew = lp * V[v].lp_gain[s];
        /* Gain above one at the fundamental is safe; the loop high-pass makes
         * the net gain fall to zero at DC and at sub-fundamental modes. */
        {
          float dcin = renew;
          V[v].dc[s] += V[v].dc_a[s] * (dcin - V[v].dc[s]);
          renew = dcin - V[v].dc[s];
        }
        {
          int n = V[v].dp_n[s], q;
          float da = V[v].dp_a[s];
          for (q = 0; q < n; q++) {
            float yo = da * renew + V[v].dp_s[s][q];
            V[v].dp_s[s][q] = renew - da * yo;
            renew = yo;
          }
        }
        /* In-phase motion loses energy at the bridge; the aftersound lives
         * in the difference between the strings. */
        renew -= V[v].bridge * avg;
        /* Release is a time in seconds.  Its per-pass coefficient is cached at
         * note-off, so vd_exp2 is not called once per string per sample. */
        renew *= V[v].dec[s] * (V[v].rel_s > 0.0f ? V[v].rel_dec[s] : 1.0f);
        if (vd_absf(renew) < 1.0e-9f) renew = 0.0f;
        LINE[v][s][pos] = renew;
        V[v].pos[s] = next;
        /* Unequal bridge pickup weights let the out-of-phase aftersound be
         * heard; a plain average would cancel exactly once the common mode
         * has decayed. */
        {
          /* A bridge delivers force, closer to the string slope than to its
           * displacement.  The scaled first difference keeps the fundamental
           * at the same level while adding the upper partials a real bridge
           * radiates. */
          float w = 1.0f;
          float pickup = y * 0.89f
                       + (yc - V[v].yp[s]) * V[v].bridge_norm * 0.11f;
          V[v].yp[s] = yc;
          if (nstr == 2) w = s == 0 ? 0.60f : 0.40f;
          else if (nstr >= 3) w = s == 0 ? 0.50f : (s == 1 ? 0.32f : 0.18f);
          vs += pickup * w;
          /* Force into the soundboard is closer to string slope than to
           * displacement; keep this separate from the microphone pickup. */
          vf += pickup * w;
        }
      }
      /* Split the bridge force into the three register buses used by the
       * soundboard coupling curves.  Doing this once per voice keeps the
       * per-mode filter loop at fifty taps, not fifty times thirty-two. */
      bf_bass += vf * V[v].zone_bass;
      bf_mid += vf * V[v].zone_mid;
      bf_treble += vf * V[v].zone_treble;
      for (ns = nstr; ns < JO_STRINGS; ns++) { /* keep old voices from being read after a register change */
        V[v].pos[ns] = 0;
      }
      {
        /* STK-style hammer: noise shaped by four cascaded one-poles.  Harder
         * felt opens the poles, soft felt stays round and low; the same signal
         * also feeds the board so the attack is a strike, not a pluck. */
        float ham = noise();
        for (h = 0; h < 4; h++) {
          V[v].hammer_lp[h] += V[v].hammer_a * (ham - V[v].hammer_lp[h]);
          ham = V[v].hammer_lp[h];
        }
        ham *= V[v].hammer_env;
        vs += ham * (0.55f + 0.45f * E.hardness);
        hammer_bus += ham;
        V[v].hammer_env *= V[v].hammer_dec;
      }
      /* Felt swallows the first bright edge, then releases it as the hammer
       * settles into the string.  This is a short damping of the string signal,
       * not a second soundboard layer. */
      {
        float raw_vs = vs;
        float t = (float)V[v].age / (float)V[v].attack_damp_len;
        V[v].attack_lp += V[v].attack_lp_a * (raw_vs - V[v].attack_lp);
        if (t < 1.0f) {
          float w = t * t * (3.0f - 2.0f * t);
          float mix = 1.0f - V[v].attack_mix * (1.0f - w);
          vs = V[v].attack_lp + (raw_vs - V[v].attack_lp) * mix;
        }
      }
      /* Felt takes a few milliseconds to load the string; ease the voice in
       * so the first sample is not a full-amplitude percussion transient. */
      {
        float att = V[v].attack_len;
        if ((float)V[v].age < att) vs *= (float)V[v].age / att;
      }
      if (vd_absf(vs) < 1.0e-6f) V[v].quiet++; else V[v].quiet = 0;
      if (V[v].quiet > (V[v].released ? (int)SR : (int)(SR * 12))) V[v].active = 0;
      bus += vs;
      raw_l += vs * (0.5f - 0.22f * V[v].pan * MIC_WIDTH);
      raw_r += vs * (0.5f + 0.22f * V[v].pan * MIC_WIDTH);
    }

    /* Duplex: a short, lightly feedback-delayed copy of the string bus. */
    dup_l = DUP[0][DUP_POS];
    dup_r = DUP[1][DUP_POS];
    if (!(diag & JO_DIAG_DUPLEX)) { dup_l = 0.0f; dup_r = 0.0f; }
    DUP_LP[0] += 0.24f * (dup_l - DUP_LP[0]);
    DUP_LP[1] += 0.24f * (dup_r - DUP_LP[1]);
    DUP[0][DUP_POS] = bus + DUP_LP[0] * E.dup_fb;
    DUP[1][DUP_POS] = bus + DUP_LP[1] * E.dup_fb * 0.82f;
    DUP_POS++;
    if (DUP_POS >= DUP_LEN) DUP_POS = 0;

    /* Sympathetic resonators are only audible with sustain. While damped,
     * decay their stored energy without spending a resonator tick per mode. */
    if ((diag & JO_DIAG_SYM) && SUSTAIN) {
      float g = 0.15f * (0.25f + 0.75f * E.sympathetic);
      float in = bus + dup_l * 0.15f;
      for (j = 0; j < JO_SYM_MODES; j++) {
        float y;
        resonator(&SY_Y1[j], &SY_Y2[j], SY_A1[j], SY_A2[j], SY_B0[j], in);
        y = SY_Y1[j] * g;
        sym_l += y * (1.0f - 0.5f * SY_PAN[j]);
        sym_r += y * (1.0f + 0.5f * SY_PAN[j]);
      }
    } else {
      for (j = 0; j < JO_SYM_MODES; j++) {
        SY_Y1[j] *= SY_DAMP;
        SY_Y2[j] *= SY_DAMP;
      }
    }

    /* Mechanics: low-level thumps, clicks and damper lift. */
    for (j = 0; j < 5; j++) MECH_ENV[j] *= MECH_DEC[j];
    if (diag & JO_DIAG_MECH) {
      click = noise() * (MECH_ENV[JO_MECH_KEY_DOWN] + MECH_ENV[JO_MECH_KEY_UP]
                         + MECH_ENV[JO_MECH_DAMPER_LIFT]);
      mech = noise() * MECH_ENV[JO_MECH_PEDAL_DOWN] + noise() * MECH_ENV[JO_MECH_PEDAL_UP];
      MECH_HP += 0.25f * (click - MECH_HP);
      click -= MECH_HP;
    } else {
      click = 0.0f;
      mech = 0.0f;
    }

    /* Soundboard and cabinet modes: fifty modal resonators driven by the
     * register-split bridge force, so bass and treble notes excite different
     * parts of the board instead of the same generic boom. */
    BODY_LP += BODY_HP_A * (bus - BODY_LP);
    hi_trans = bus - BODY_LP;
    if (diag & JO_DIAG_BODY) {
      float sb = 0.35f + 0.65f * E.soundboard;
      float air_body;
      for (j = 0; j < JO_BODY_MODES; j++) {
        float ex = (bf_bass * BD_CB[j] + bf_mid * BD_CM[j] + bf_treble * BD_CT[j])
                   * (0.65f + 0.35f * E.model_bridge) * sb;
        /* The hammer contact still enters the board, rolled off in the top
         * so the noise floor does not become a cymbal. */
        ex += hammer_bus * (2.2f / (1.0f + BD_FREQ[j] * 0.0012f));
        ex += (sym_l + sym_r) * 0.025f * BD_CM[j];
        ex += mech * 0.22f * BD_CB[j];
        resonator(&BD_Y1[j], &BD_Y2[j], BD_A1[j], BD_A2[j], BD_B0[j], ex);
        body_l += BD_Y1[j] * BD_PANL[j];
        body_r += BD_Y1[j] * BD_PANR[j];
      }
      mid_body = vd_svf_tick(&BODY_MID, &BODY_MID_C, bus).bp;
      pres_body = vd_svf_tick(&BODY_PRES, &BODY_PRES_C, bus).bp;
      air_body = vd_svf_tick(&BODY_AIR, &BODY_AIR_C, bus).lp
                 * 3.10f * E.soundboard;
      body_l = body_l * sb + mid_body * 2.20f * E.soundboard
               + pres_body * 0.70f * E.soundboard + air_body;
      body_r = body_r * sb + mid_body * 2.20f * E.soundboard
               + pres_body * 0.70f * E.soundboard + air_body;
    }

    /* Aliquot overtones live with the duplex layer: a short, bright ringing
     * that gives the unison its glass edge without a second instrument. */
    if (diag & JO_DIAG_DUPLEX) {
      float excite = hi_trans * 0.20f + dup_l * 0.15f + dup_r * 0.15f;
      for (j = 0; j < JO_ALIQUOT_MODES; j++)
        resonator(&AL_Y1[j], &AL_Y2[j], AL_A1[j], AL_A2[j], AL_B0[j], excite);
      for (j = 0; j < JO_ALIQUOT_MODES; j++) aliquot += AL_Y1[j];
    }

    /* The strings and their soundboard are the instrument; duplex, sympathetic
     * strings and mechanics are colours.  Keeping that balance means switching
     * diagnostic layers does not swing the level by more than a few dB. */
    dry_l = raw_l * 8.50f + sym_l * 0.16f + dup_l * 0.10f * E.duplex
            + body_l * 3.20f + aliquot * 0.035f + click * 0.010f;
    dry_r = raw_r * 8.50f + sym_r * 0.16f + dup_r * 0.10f * E.duplex
            + body_r * 3.20f + aliquot * 0.035f + click * 0.010f;
    dry_l += mech * 0.010f * E.pedal_res;
    dry_r += mech * 0.010f * E.pedal_res;

    /* Diagnostic bypass: bare strings, no mic/room/compression/limiter. */
    if (!(diag & JO_DIAG_OUTPUT)) {
      /* Small makeup gain now that the string core itself carries the level. */
      l = vd_tanh(dry_l * 1.5f) * 0.95f;
      r = vd_tanh(dry_r * 1.5f) * 0.95f;
      out_l[i] = l;
      out_r[i] = r;
      continue;
    }

    /* Virtual microphones: band-limit, presence, Vintage Mono, tape. */
    HP_LP[0] += HP_A * (dry_l - HP_LP[0]);
    HP_LP[1] += HP_A * (dry_r - HP_LP[1]);
    HP2_LP[0] += HP_A * ((dry_l - HP_LP[0]) - HP2_LP[0]);
    HP2_LP[1] += HP_A * ((dry_r - HP_LP[1]) - HP2_LP[1]);
    HP3_LP[0] += HP_A * ((dry_l - HP_LP[0] - HP2_LP[0]) - HP3_LP[0]);
    HP3_LP[1] += HP_A * ((dry_r - HP_LP[1] - HP2_LP[1]) - HP3_LP[1]);
    {
      float in_l = dry_l - HP_LP[0] - HP2_LP[0] - HP3_LP[0];
      float in_r = dry_r - HP_LP[1] - HP2_LP[1] - HP3_LP[1];
      vd_svf_out fl = vd_svf_tick(&MIC[0], &MIC_C[0], in_l);
      vd_svf_out fr = vd_svf_tick(&MIC[1], &MIC_C[1], in_r);
      l = fl.lp * 0.94f + fl.bp * MIC_PRESENCE * 0.40f + fl.hp * 0.016f + in_l * 0.080f;
      r = fr.lp * 0.94f + fr.bp * MIC_PRESENCE * 0.40f + fr.hp * 0.016f + in_r * 0.080f;
    }
    {
      float mid = (l + r) * 0.5f, side = (l - r) * 0.5f * MIC_WIDTH;
      l = mid + side;
      r = mid - side;
    }
    if (MIC_DRIVE > 0.005f) {
      float k = 1.0f + 3.0f * MIC_DRIVE;
      l = vd_tanh(l * k) * (1.0f / (1.0f + 0.55f * MIC_DRIVE));
      r = vd_tanh(r * k) * (1.0f / (1.0f + 0.55f * MIC_DRIVE));
    }
    /* No post-mic low-frequency injection: the previous +28x cabinet and
     * +2.6x board sum here inverted the string fundamental and produced the
     * 40-50 Hz boom.  The board is now in the dry mix, before the mic, where
     * its phase belongs. */

    /* Ambience: four fixed combs per side, mixed under the dry piano. */
    {
      float wet_l = 0.0f, wet_r = 0.0f;
      int k, c;
      for (k = 0; k < 4; k++) {
        for (c = 0; c < 2; c++) {
          int p = RV_P[c][k];
          float a = RV[c][k][p], in = c ? r : l;
          RV_F[c][k] += 0.22f * (a - RV_F[c][k]);
          RV[c][k][p] = in + RV_F[c][k] * RV_FB;
          if (vd_absf(RV[c][k][p]) < 1.0e-9f) RV[c][k][p] = 0.0f;
          if (c) wet_r += a; else wet_l += a;
          if (++RV_P[c][k] >= RV_LEN2[c][k]) RV_P[c][k] = 0;
        }
      }
      wet_l = wet_allpass(RV_AP[0][0], &RV_AP_P[0][0], RV_AP_LEN[0][0], RV_AP_G, wet_l);
      wet_l = wet_allpass(RV_AP[0][1], &RV_AP_P[0][1], RV_AP_LEN[0][1], RV_AP_G, wet_l);
      wet_r = wet_allpass(RV_AP[1][0], &RV_AP_P[1][0], RV_AP_LEN[1][0], RV_AP_G, wet_r);
      wet_r = wet_allpass(RV_AP[1][1], &RV_AP_P[1][1], RV_AP_LEN[1][1], RV_AP_G, wet_r);
      l = l * (1.0f - 0.30f * RV_MIX) + wet_l * 0.10f * RV_MIX;
      r = r * (1.0f - 0.30f * RV_MIX) + wet_r * 0.10f * RV_MIX;
    }

    /* Gentle bus compression, then a final soft limit. */
    {
      float peak = vd_maxf(vd_absf(l), vd_absf(r));
      float target = 1.0f / (1.0f + 1.4f * E.compression * peak);
      COMP_ENV += (target - COMP_ENV) * comp_coef;
      l *= COMP_ENV;
      r *= COMP_ENV;
    }
    l = vd_tanh(l * 1.15f) * 1.10f;
    r = vd_tanh(r * 1.15f) * 1.10f;
    if (l > 1.0f) l = 1.0f; else if (l < -1.0f) l = -1.0f;
    if (r > 1.0f) r = 1.0f; else if (r < -1.0f) r = -1.0f;
    if (vd_absf(l) < 1.0e-7f) l = 0.0f;
    if (vd_absf(r) < 1.0e-7f) r = 0.0f;
    out_l[i] = l;
    out_r[i] = r;
  }
}
