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
#define JO_SYM_MODES    18
#define JO_ALIQUOT_MODES 4
#define JO_BODY_MODES   7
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
  /* Two allpass sections per string give the StifKarp-style stiffness. */
  float ap_x1[JO_STRINGS][2], ap_x2[JO_STRINGS][2];
  float ap_y1[JO_STRINGS][2], ap_y2[JO_STRINGS][2];
  float ap_a1[JO_STRINGS][2], ap_a2[JO_STRINGS][2];
  float hammer_env, hammer_dec, hammer_a, hammer_lp[4], attack_mix, bridge;
  float pan, drift, variation, damp, rel_s, bridge_norm;
  float hammer_bright, hammer_core, attack_len, attack_lp, attack_lp_a;
  int attack_damp_len;
} jo_voice;

typedef struct {
  float hardness, hammer_noise, hammer_attack, brightness, string_alpha;
  float detune, drift, decay, release;
  float sympathetic, duplex, duplex_ms, dup_fb;
  float soundboard, cabinet, pedal_res;
  float mech_level, key_noise, pedal_noise, damper_noise;
  float mic, ambience, tape, compression, width, inharmonicity, felt;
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
static const int SY_NOTE[JO_SYM_MODES] = {
  36, 40, 43, 45, 48, 52, 55, 57, 60, 62, 64, 67,
  69, 72, 74, 76, 79, 81
};

/* Aliquot partials: the high, glassy overtones of a struck unison. */
static float AL_Y1[JO_ALIQUOT_MODES], AL_Y2[JO_ALIQUOT_MODES];
static float AL_A1[JO_ALIQUOT_MODES], AL_A2[JO_ALIQUOT_MODES], AL_B0[JO_ALIQUOT_MODES];
static const float AL_HZ[JO_ALIQUOT_MODES] = { 2400.0f, 3100.0f, 3900.0f, 5200.0f };

/* Soundboard: 95, 180, 320, 640, 1250 Hz; cabinet: 48 and 240 Hz.
 * The modes are driven by transient energy, not by a continuous bus hum. */
static float BD_Y1[JO_BODY_MODES], BD_Y2[JO_BODY_MODES];
static vd_svf BODY_MID, BODY_PRES;
static vd_svf_c BODY_MID_C, BODY_PRES_C;
static float BODY_LP, BODY_HP_A, BRIGHT_COEF, ATTACK_LP_HZ, DC_A;
static float BD_A1[JO_BODY_MODES], BD_A2[JO_BODY_MODES], BD_B0[JO_BODY_MODES];
static const float BD_HZ[JO_BODY_MODES] = {
  95.0f, 180.0f, 320.0f, 640.0f, 1250.0f, 48.0f, 240.0f
};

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

static void mode_coef(float *a1, float *a2, float *b0, float hz, float q, float gain)
{
  float r = 1.0f - 3.14159265f * hz / (q * SR);
  /* Low soundboard modes need a longer ring than the old 0.9995 ceiling.
   * High modes never reach it, so this only affects the wooden body. */
  if (r > 0.9999f) r = 0.9999f;
  if (r < 0.90f) r = 0.90f;
  *a1 = 2.0f * r * vd_sin(hz / SR + 0.25f);
  *a2 = -r * r;
  *b0 = (1.0f - r) * gain;
}

/* STK StifKarp uses cascaded allpasses to stretch the upper partials.  This
 * is the same two-pole form, kept tiny so the pitch stays anchored. */
static float allpass_tick(float *x1, float *x2, float *y1, float *y2,
                          float a1, float a2, float in)
{
  float y = a2 * in + a1 * *x1 + *x2 - a2 * *y2 - a1 * *y1;
  *x2 = *x1;
  *x1 = in;
  *y2 = *y1;
  *y1 = y;
  return y;
}

/* atan(q) series for |q| <= 0.95; error below 0.001 rad. */
static float atan_series(float q)
{
  float q2;
  if (q > 0.95f) q = 0.95f;
  if (q < -0.95f) q = -0.95f;
  q2 = q * q;
  return q * (1.0f + q2 * (-0.33333333f + q2 * (0.2f
        + q2 * (-0.14285715f + q2 * (0.11111111f
        + q2 * (-0.09090909f + q2 * 0.07692308f))))));
}

/* atan is only accurate near zero; use the reciprocal identity outside it. */
static float atan_full(float q)
{
  if (q > 0.95f) return JO_PI * 0.5f - atan_series(1.0f / q);
  if (q < -0.95f) return -JO_PI * 0.5f - atan_series(1.0f / q);
  return atan_series(q);
}

/* No vd_atan2 in the SDK; this covers both quadrants well enough for delays. */
static float arg_approx(float re, float im)
{
  if (re > 0.0f) return atan_full(im / re);
  if (re < 0.0f) return (im >= 0.0f ? JO_PI : -JO_PI) + atan_full(im / re);
  return im >= 0.0f ? JO_PI * 0.5f : -JO_PI * 0.5f;
}

/* Frequency response of the mixed one-pole string loop filter.  The phase
 * delay is subtracted from the delay-line length so brightness does not pull
 * the note flat.  The caller compensates the magnitude at the fundamental. */
static void loop_resp(float b, float a, float w, float *mag, float *delay)
{
  float p = 1.0f - a, turns = w / JO_TWOPI;
  float c = jo_cos_t(turns), s = jo_sin_t(turns);
  float dr = 1.0f - p * c, di = p * s;
  float d2 = dr * dr + di * di;
  float re, im;
  if (d2 < 1.0e-8f) d2 = 1.0e-8f;
  re = b + (1.0f - b) * a * dr / d2;
  im = -(1.0f - b) * a * di / d2;
  if (re < 0.0001f) re = 0.0001f;
  *mag = vd_sqrt(re * re + im * im);
  *delay = -arg_approx(re, im) / w;
}

/* Find the least bypass that keeps the loop magnitude at or above target.
 * Raising b is a stable alternative to a scalar gain above one: the mixed
 * one-pole/direct filter never exceeds unity at any frequency, so the explicit
 * T60 coefficient is the only decay the string sees. */
static float comp_b(float b, float a, float w, float target)
{
  float p = 1.0f - a, turns = w / JO_TWOPI;
  float c = jo_cos_t(turns), s = jo_sin_t(turns);
  float dr = 1.0f - p * c, di = p * s;
  float d2 = dr * dr + di * di;
  float lr, li, ar, ai, aa, bb, cc, disc, r1, r2, cand, best = b, bestm = -1.0f;
  float mag, delay;
  int qi;
  loop_resp(b, a, w, &mag, &delay);
  if (mag >= target) return b;
  if (d2 < 1.0e-8f) d2 = 1.0e-8f;
  lr = a * dr / d2;
  li = -a * di / d2;
  ar = 1.0f - lr;
  ai = -li;
  aa = ar * ar + ai * ai;
  bb = 2.0f * (lr * ar + li * ai);
  cc = lr * lr + li * li - target * target;
  disc = bb * bb - 4.0f * aa * cc;
  if (disc < 0.0f || aa < 1.0e-12f) return 1.0f;
  disc = vd_sqrt(disc);
  r1 = (-bb + disc) / (2.0f * aa);
  r2 = (-bb - disc) / (2.0f * aa);
  for (qi = 0; qi < 2; qi++) {
    cand = qi ? r2 : r1;
    if (cand < b || cand > 1.0f) continue;
    loop_resp(cand, a, w, &mag, &delay);
    if (mag >= target && mag > bestm) { best = cand; bestm = mag; }
  }
  return bestm < 0.0f ? 1.0f : best;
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
  /* The loop filter must stay near unity at the fundamental or it silently
   * eats the T60 we set below.  A higher pole cutoff still attenuates upper
   * partials, so brightness remains a colour rather than a decay control. */
  E.string_alpha = 0.220f + 0.160f * E.brightness;
  /* Keep the duplex a colour, not a second instrument. */
  E.dup_fb = 0.06f + 0.20f * E.duplex;
}

static void compute_block_coeffs(void)
{
  static const float LOWS[5] = { 4200.0f, 3800.0f, 3600.0f, 3200.0f, 3800.0f };
  static const float HIGHS[5] = { 110.0f, 130.0f, 140.0f, 90.0f, 140.0f };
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
  /* Keep the 95 Hz soundboard mode but remove sub-bass/DC hum. */
  BODY_HP_A = 1.0f - vd_coef(1.0f / (JO_TWOPI * 70.0f), SR);
  BRIGHT_COEF = 1.0f - vd_coef(0.045f, SR);
  /* Sub-audio DC stopper; with b <= 1 the loop gain stays <= 1 everywhere. */
  DC_A = 1.0f - vd_coef(1.0f / (JO_TWOPI * 0.5f), SR);
  /* Felt absorbs the first high-frequency edge while the string settles. */
  ATTACK_LP_HZ = 900.0f + 200.0f * E.soundboard - 120.0f * E.felt;
  if (ATTACK_LP_HZ < 750.0f) ATTACK_LP_HZ = 750.0f;
  if (ATTACK_LP_HZ > 1250.0f) ATTACK_LP_HZ = 1250.0f;
  vd_svf_set(&MIC_C[0], MIC_LOW, 0.707f, SR);
  vd_svf_set(&MIC_C[1], MIC_LOW, 0.707f, SR);
  /* Broad soundboard presence: the wooden midrange, not a 1 kHz peak. */
  vd_svf_set(&BODY_MID_C, 430.0f, 0.70f, SR);
  vd_svf_set(&BODY_PRES_C, 2200.0f, 0.75f, SR);

  DUP_LEN = (int)(SR * E.duplex_ms * 0.001f);
  if (DUP_LEN < 64) DUP_LEN = 64;
  if (DUP_LEN > JO_DUPLEX_MAX - 2) DUP_LEN = JO_DUPLEX_MAX - 2;

  for (i = 0; i < JO_SYM_MODES; i++) {
    float r = 0.974f + 0.025f * E.sympathetic;
    float hz = vd_mtof(SY_NOTE[i]);
    if (SUSTAIN) r += 0.002f;
    if (r > 0.9995f) r = 0.9995f;
    SY_A1[i] = 2.0f * r * vd_sin(hz / SR + 0.25f);
    SY_A2[i] = -r * r;
    SY_B0[i] = (1.0f - r) * 1.4f;
    SY_PAN[i] = ((i % 6) - 2.5f) * 0.12f;
  }

  /* Keep the plate bandwidth wide; the wooden bloom comes from the per-note
   * low-mode excitation below, not from narrowing the resonances. */
  {
    static const float BD_Q[JO_BODY_MODES] = { 6.0f, 6.0f, 6.0f, 6.0f, 6.0f, 9.0f, 9.0f };
    for (m = 0; m < JO_BODY_MODES; m++) {
      float gains[JO_BODY_MODES];
      float q = BD_Q[m] + 5.0f * E.cabinet;
      gains[0] = 0.90f + 0.40f * E.pedal_res;
      gains[1] = 0.75f;
      gains[2] = 0.85f + 0.25f * E.brightness;
      gains[3] = 0.38f + 0.20f * E.brightness;
      gains[4] = 0.22f + 0.16f * E.brightness;
      gains[5] = 0.45f * E.cabinet;
      gains[6] = 0.02f * E.cabinet;
      if (E.body == 1) gains[1] *= 1.25f;     /* upright box */
      if (E.body == 2 || E.body == 3) gains[3] *= 1.35f;
      mode_coef(&BD_A1[m], &BD_A2[m], &BD_B0[m], BD_HZ[m], q, gains[m]);
    }
  }

  /* Aliquot modes ring briefly on attacks and with the duplex colour. */
  for (m = 0; m < JO_ALIQUOT_MODES; m++)
    mode_coef(&AL_A1[m], &AL_A2[m], &AL_B0[m], AL_HZ[m],
              10.0f + 8.0f * E.duplex, 0.18f + 0.35f * E.duplex);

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
      for (k = 0; k < 2; k++) {
        V[v].ap_x1[s][k] = 0.0f; V[v].ap_x2[s][k] = 0.0f;
        V[v].ap_y1[s][k] = 0.0f; V[v].ap_y2[s][k] = 0.0f;
        V[v].ap_a1[s][k] = 0.0f; V[v].ap_a2[s][k] = 0.0f;
      }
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
      for (k = 0; k < 2; k++) {
        V[v].ap_x1[s][k] = 0.0f; V[v].ap_x2[s][k] = 0.0f;
        V[v].ap_y1[s][k] = 0.0f; V[v].ap_y2[s][k] = 0.0f;
      }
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
  if (!c) return;
  CTRL = *c;
  compute_eff();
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
    for (i = 0; i < JO_BODY_MODES; i++) BD_Y1[i] += 0.008f * E.pedal_res;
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
  float vel0, amp, strike, cents0, stretch, mean, base_br, steady_br, sv, ds;
  float attack_s, t60, stiff, f, step, r2;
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

  /* Compressible felt.  A soft blow only deforms the outer felt; a hard blow
   * pushes through it into the denser core.  The exponent gives pp a round,
   * dark attack while ff becomes bright and more percussive.  Smooth crossfades
   * keep the transition continuous, and felt piano scenes delay core contact. */
  press = vd_pow(vel0, 2.2f) * (0.70f + 0.60f * E.hardness)
          * (1.0f - 0.40f * E.felt);
  soft = 1.0f - smoothstep(0.12f, 0.45f, press);
  core = smoothstep(0.55f, 1.05f, press);
  mid = clamp01(1.0f - soft - core);
  zone_bright = 0.06f * soft + 0.26f * mid + 0.60f * core;
  zone_noise = 0.20f * soft + 0.45f * mid + 0.80f * core;
  eff_hard = clamp01(E.hardness + 0.25f * (zone_bright - 0.26f));
  V[v].hammer_bright = zone_bright;
  V[v].hammer_core = core;

  /* A narrow contact pulse carries less area; make up level at the string. */
  amp = (0.062f + 0.030f * E.felt) * vd_pow(vel0, 1.25f);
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
  V[v].attack_mix = clamp01(0.10f + 0.42f * soft + 0.12f * mid + 0.10f * E.felt);
  V[v].attack_damp_len = (int)((0.018f + 0.045f * soft + 0.012f * mid
                               + 0.020f * E.felt) * SR);
  if (V[v].attack_damp_len < 1) V[v].attack_damp_len = 1;
  {
    float damp_hz = vd_clamp(ATTACK_LP_HZ + 180.0f * soft - 80.0f * core,
                             750.0f, 1300.0f);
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
   * enough that the fundamental still rings instead of being eaten per pass. */
  V[v].bridge = vd_clamp(2.3f / (4.0f * vd_mtof(note)), 0.0002f, 0.0133f);
  base_br = vd_clamp(0.46f + 0.07f * E.brightness + 0.06f * zone_bright
                     + 0.02f * eff_hard, 0.0f, 0.98f);
  steady_br = vd_clamp(0.12f + 0.07f * E.brightness
                       + 0.04f * V[v].hammer_bright, 0.0f, 0.98f);
  /* The bridge sees the speaking-length fundamental, not the detuned last
   * unison.  This one transform sets both the force pickup and the amount of
   * common motion shared between the strings of the unison. */
  V[v].bridge_norm = 1.0f / vd_maxf(JO_TWOPI * vd_mtof(note) / SR, 0.001f);

  for (s = 0; s < V[v].nstr; s++) {
    float cents, hz, target, line_target, apd = 0.0f, fd0 = 0.0f, fdS = 0.0f;
    float b0, mag0 = 1.0f, magS = 1.0f, w0, B, norm, D;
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

    /* Stiff strings stretch the upper partials.  Real inharmonicity rises
     * steeply into the treble, so the allpass pole follows a B(n) curve
     * instead of using one global value. */
    B = 0.0002f * vd_exp2((float)(note - 60) / 10.0f);
    if (B < 0.00015f) B = 0.00015f;
    if (B > 0.010f) B = 0.010f;
    norm = clamp01((B - 0.00015f) / 0.00985f);
    stiff = 0.58f + 0.30f * E.inharmonicity + 0.20f * norm;
    if (stiff > 0.82f) stiff = 0.82f;
    r2 = stiff * stiff;
    f = 2.0f * hz;
    step = (0.25f * SR - f) * 0.25f;
    if (step < 0.0f) step = 0.0f;
    for (k = 0; k < 2; k++) {
      float ff = f + (float)k * step;
      float wt = hz / SR, ft, a1, a2, cw, sw, cw2, sw2;
      float nr, ni, dr, di, re, im, ang;
      if (ff > 0.45f * SR) ff = 0.45f * SR;
      ft = ff / SR;
      a1 = -2.0f * stiff * jo_cos_t(ft);
      a2 = r2;
      V[v].ap_a1[s][k] = a1;
      V[v].ap_a2[s][k] = a2;
      V[v].ap_x1[s][k] = 0.0f; V[v].ap_x2[s][k] = 0.0f;
      V[v].ap_y1[s][k] = 0.0f; V[v].ap_y2[s][k] = 0.0f;
      /* Exact phase delay at the fundamental, not group delay.  Both response
       * polynomials are formed without atan2. */
      cw = jo_cos_t(wt);
      sw = jo_sin_t(wt);
      cw2 = jo_cos_t(2.0f * wt);
      sw2 = jo_sin_t(2.0f * wt);
      nr = a2 + a1 * cw + cw2;
      ni = -a1 * sw - sw2;
      dr = 1.0f + a1 * cw + a2 * cw2;
      di = -a1 * sw - a2 * sw2;
      re = nr * dr + ni * di;
      im = ni * dr - nr * di;
      ang = arg_approx(re, im);
      if (ang > 0.0f) ang -= JO_TWOPI;   /* unwrap the allpass phase */
      apd += -ang / (JO_TWOPI * wt);
    }

    /* Allpass interpolation has unity gain at every frequency; the mixed
     * one-pole loop filter does not.  Rather than a scalar gain above one
     * (which also lifts DC and creates sub-fundamental howling), raise the
     * direct-path mix until the fundamental loses under 0.1 dB per pass.
     * The filter remains inside the unit circle, so dec sets the whole T60. */
    w0 = JO_TWOPI * hz / SR;
    b0 = vd_clamp(base_br * (1.0f + 0.035f * sv), 0.0f, 0.98f);
    loop_resp(b0, E.string_alpha, w0, &mag0, &fd0);
    loop_resp(steady_br, E.string_alpha, w0, &magS, &fdS);
    /* Piano strings lose upper partials faster than the fundamental.  Leaving
     * a little loop loss at f0 is what lets the mixed low-pass attenuate the
     * harmonics instead of being bypassed almost completely. */
    b0 = comp_b(b0, E.string_alpha, w0, 0.995f);
    steady_br = comp_b(steady_br, E.string_alpha, w0, 0.997f);
    /* Keep the phase correction of the final (bright) filter. */
    loop_resp(steady_br, E.string_alpha, w0, &magS, &fdS);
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
    V[v].lp_gain[s] = 1.0f;
    V[v].lp_gain_tgt[s] = 1.0f;
    ds = t60 * (1.0f + 0.030f * sv + 0.012f * V[v].variation);
    if (ds < 0.15f) ds = 0.15f;
    /* renew is applied once per delay-line pass, whose period is len/SR. */
    V[v].dec[s] = vd_exp2(-9.966f * ((float)len / SR) / ds);
    V[v].br[s] = b0;
    V[v].br_tgt[s] = steady_br;
    V[v].lvl[s] = 0.86f + 0.07f * (float)s + 0.04f * V[v].variation * sv;
    V[v].hit[s] = strike * (1.0f + 0.05f * sv + 0.02f * V[v].variation);
    {
      /* Hammer/string contact lasts about 0.6-3.6 ms; hard blows are shorter.
       * The pulse cannot exceed a quarter of the string's period. */
      float tc = (0.0006f + 0.0030f * vd_exp2(-(float)(note - JO_MIN_NOTE) / 30.0f))
                 * (1.3f - 0.6f * vel0);
      float w = tc * SR;
      if (w > 0.25f * (float)len) w = 0.25f * (float)len;
      if (w < 2.0f) w = 2.0f;
      V[v].spread[s] = w;
    }

    /* Narrow raised-cosine hammer contact.  The old broad triangle plus two
     * smoothing passes was a guitar pluck; this is a short felt indentation. */
    mean = 0.0f;
    {
      float centre = V[v].hit[s] * (float)len;
      for (i = 0; i < len; i++) {
        float d = vd_absf((float)i - centre);
        float u = d / (0.5f * V[v].spread[s]);
        float g = 0.0f;
        if (u < 1.0f) g = 0.5f * (1.0f + vd_sin(0.5f * u + 0.25f));
        LINE[v][s][i] = g * amp * V[v].lvl[s] * (1.0f + 0.03f * noise());
        mean += LINE[v][s][i];
      }
    }
    mean /= (float)len;
    for (i = 0; i < len; i++) LINE[v][s][i] -= mean;
    for (i = len; i < JO_LINE; i += 64) LINE[v][s][i] = 0.0f;
  }
  /* The hammer also kicks the board through the pin block.  A short modal
   * impulse gives the attack a wooden body without changing the strings'
   * damping, pitch or long decay. */
  {
    float wood = 0.00016f * vd_pow(vel0, 1.35f)
                 * (0.55f + 0.45f * E.soundboard)
                 * (0.70f + 0.30f * E.cabinet);
    BD_Y1[0] += wood;
    BD_Y1[1] += wood * 0.70f;
    BD_Y1[2] += wood * 0.35f;
    BD_Y1[5] += wood * 0.60f * E.cabinet;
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
    float sym_l = 0.0f, sym_r = 0.0f, body = 0.0f, body_low = 0.0f;
    float body_low_mid = 0.0f, mid_body = 0.0f, pres_body = 0.0f;
    float hi_trans = 0.0f, aliquot = 0.0f, hammer_bus = 0.0f;
    float bridge_force = 0.0f;
    float dup_l, dup_r, dry_l, dry_r, l, r;
    float click, mech;
    int j, h;

    for (v = 0; v < JO_VOICES; v++) {
      float vs = 0.0f, y3[JO_STRINGS], avg = 0.0f;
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
        float y = y3[s], yc, lp, renew, bright;
        if (next >= V[v].len[s]) next = 0;
        /* The three strings meet at one bridge pin.  A small share of the
         * common motion is exchanged before the loop filter, the signal-space
         * equivalent of displacement continuity and the shared hammer shank. */
        yc = y + V[v].bridge * 0.18f * (avg - y);
        lp = V[v].lp[s] + E.string_alpha * (yc - V[v].lp[s]);
        V[v].lp[s] = lp;
        /* Bright hammer contact darkens into the string's steady tone. */
        bright = V[v].br[s] + (V[v].br_tgt[s] - V[v].br[s]) * BRIGHT_COEF;
        V[v].br[s] = bright;
        V[v].lp_gain[s] += (V[v].lp_gain_tgt[s] - V[v].lp_gain[s]) * BRIGHT_COEF;
        renew = (yc * bright + lp * (1.0f - bright)) * V[v].lp_gain[s];
        /* Gain above one at the fundamental is safe; the loop high-pass makes
         * the net gain fall to zero at DC and at sub-fundamental modes. */
        {
          float dcin = renew;
          V[v].dc[s] += V[v].dc_a[s] * (dcin - V[v].dc[s]);
          renew = dcin - V[v].dc[s];
        }
        renew = allpass_tick(&V[v].ap_x1[s][0], &V[v].ap_x2[s][0],
                             &V[v].ap_y1[s][0], &V[v].ap_y2[s][0],
                             V[v].ap_a1[s][0], V[v].ap_a2[s][0], renew);
        renew = allpass_tick(&V[v].ap_x1[s][1], &V[v].ap_x2[s][1],
                             &V[v].ap_y1[s][1], &V[v].ap_y2[s][1],
                             V[v].ap_a1[s][1], V[v].ap_a2[s][1], renew);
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
          bridge_force += pickup * w;
        }
      }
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

    /* Sympathetic strings: mostly active with the pedal down. */
    if (diag & JO_DIAG_SYM) {
      for (j = 0; j < JO_SYM_MODES; j++) {
        float y, g = (SUSTAIN ? 0.42f : 0.05f) * (0.25f + 0.75f * E.sympathetic);
        resonator(&SY_Y1[j], &SY_Y2[j], SY_A1[j], SY_A2[j], SY_B0[j], bus + dup_l * 0.15f);
        y = SY_Y1[j] * g;
        sym_l += y * (1.0f - 0.5f * SY_PAN[j]);
        sym_r += y * (1.0f + 0.5f * SY_PAN[j]);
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

    /* Soundboard and cabinet modes. */
    BODY_LP += BODY_HP_A * (bus - BODY_LP);
    hi_trans = bus - BODY_LP;
    if (diag & JO_DIAG_BODY) {
      float excite;
      /* The board is driven by bridge force, not by a plain signal sum.  The
       * transient part is retained so the first few milliseconds still have
       * the hammer edge; subtracting the bus low-pass prevents a sub-bass
       * drone from the extra slope component. */
      excite = hi_trans * 0.24f + (bridge_force - BODY_LP) * 0.12f
             + sym_l * 0.05f + sym_r * 0.05f + mech * 0.35f;
      for (j = 0; j < JO_BODY_MODES; j++) {
        float hit = hammer_bus * 4.0f;
        /* Let the low board and cabinet take the impact as wood, rather than
         * sending all of it into the upper, metallic modes. */
        if (j == 0 || j == 5) hit *= 0.36f;
        else if (j >= 2 && j <= 4) hit *= 0.50f;
        else hit *= 0.55f;
        resonator(&BD_Y1[j], &BD_Y2[j], BD_A1[j], BD_A2[j], BD_B0[j], excite + hit);
      }
      mid_body = vd_svf_tick(&BODY_MID, &BODY_MID_C, bus).bp;
      pres_body = vd_svf_tick(&BODY_PRES, &BODY_PRES_C, bus).bp;
      /* Low soundboard and cabinet modes radiate directly; keeping them out
       * of the mic high-pass is what gives the strings their body. */
      body_low = BD_Y1[5] * E.cabinet;
      body_low_mid = ((BD_Y1[0] + BD_Y1[1]) * 0.6f + BD_Y1[2] * 2.0f)
                     * E.soundboard;
      body = 0.0f;
      for (j = 0; j < 5; j++) body += BD_Y1[j];
      body *= E.soundboard;
      body += mid_body * 4.15f * E.soundboard;
      body += pres_body * 1.30f * E.soundboard;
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
            + body * 4.60f + aliquot * 0.08f + click * 0.010f;
    dry_r = raw_r * 8.50f + sym_r * 0.16f + dup_r * 0.10f * E.duplex
            + body * 4.60f + aliquot * 0.08f + click * 0.010f;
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
    /* Direct soundboard/cabinet radiation, centred and below the mic HP. */
    l += body_low * 28.00f + body_low_mid * 2.60f;
    r += body_low * 28.00f + body_low_mid * 2.60f;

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
