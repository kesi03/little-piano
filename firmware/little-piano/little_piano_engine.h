/* Little Piano -- a non-sampled piano recording system for VIBE FM.
 *
 * The engine is a fixed-memory, allocation-free audio-flow module.  Every note
 * is three slightly detuned Karplus-Strong strings struck by a nonlinear
 * hammer.  Each string carries a light StifKarp-style allpass stiffness, with
 * aliquot, duplex and sympathetic resonators around it.  A 50-mode
 * soundboard with register-dependent bridge coupling, cabinet modes, pedal/key
 * mechanics, virtual microphones, tape colour and a small ambience network
 * complete the instrument.  No samples, no IRs, no host calls.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef LITTLE_PIANO_ENGINE_H
#define LITTLE_PIANO_ENGINE_H

#include "vibe.h"

#define JO_CTRL_COUNT 27
#define JO_MODEL_COUNT 20

/* Compact per-instrument DSP description.  All 20 pianos share one engine.
 * The voicing values are baked into the preset controls by
 * little_piano_model_voice(); the physical values (hammer law, bridge, board,
 * Q, duplex and radiation) stay in the engine.  A few models also carry their
 * own 50-mode board fingerprint. */
typedef struct {
  const char *name;
  float hammer_k;       /* felt stiffness / attack weight */
  float hammer_exp;     /* velocity exponent */
  float inharm;         /* B multiplier */
  float detune;         /* unison spread in cents */
  float bridge;         /* bridge coupling multiplier */
  float bright;         /* board brightness tilt */
  float q;              /* board Q multiplier */
  float duplex;         /* duplex / aliquot amount */
  float resonance;      /* sympathetic and pedal-body amount */
  float hf;             /* radiation high-frequency weight */
  float freq_scale;     /* board size, used when modes == 0 */
  const float *modes;   /* optional 50-mode fingerprint */
} little_piano_model;

extern const little_piano_model JO_MODELS[JO_MODEL_COUNT];

void little_piano_set_model(int model);
int little_piano_model_index(void);
const char *little_piano_model_name(int model);

/* Diagnostic layer mask.  JO_DIAG_ALL is the normal, complete sound.
 * Clear a bit to hear how much that stage contributes, or clear them all
 * for the bare hammer + three-string piano. */
#define JO_DIAG_DUPLEX   0x01
#define JO_DIAG_SYM      0x02
#define JO_DIAG_BODY     0x04
#define JO_DIAG_MECH     0x08
#define JO_DIAG_OUTPUT   0x10
#define JO_DIAG_ALL      0x1F

typedef struct {
  float character;      /* 0 = Subdued, 1 = Agitated: changes several things at once */
  float hardness;       /* hammer felt: 0 warm/round/dark, 1 bright/metallic */
  float hammer_noise;   /* level of the strike noise burst */
  float hammer_attack;  /* 0 soft and slow, 1 sharp and immediate */
  float brightness;     /* string / hammer brightness */
  float detune;         /* unison spread in cents: -1, 0, +1 by default */
  float drift;          /* random per-note tuning variation, 0..1 = up to +-0.5 cents */
  float decay;          /* string decay length */
  float release;        /* damper speed after key up without sustain */
  float sympathetic;    /* ringing of all undamped strings */
  float duplex;         /* speaking/non-speaking length sparkle */
  float duplex_ms;      /* 6..25 ms feedback delay */
  float soundboard;     /* 95 / 180 / 320 / 640 / 1250 Hz body modes */
  float cabinet;        /* cabinet resonance behind the soundboard */
  float pedal_res;      /* pedal-down body lift */
  float mech_level;     /* master mechanics level; 0.12 is roughly -40 dB */
  float key_noise;      /* key down / key up mechanics */
  float pedal_noise;    /* pedal thump and lift */
  float damper_noise;   /* damper lift on pedal down */
  float mic;            /* 0 Close, 1 Jazz, 2 Floor, 3 Vintage Mono, 4 Ambience */
  float ambience;       /* extra room send */
  float tape;           /* tape saturation and bandwidth */
  float compression;    /* gentle bus compression */
  float width;          /* stereo width */
  float inharmonicity;  /* stiffness / stretched partials */
  float body;           /* 0 grand, 1 upright, 2 tack, 3 saloon, 4 honky-tonk, 5 felt, 6 tape */
  float felt;           /* felt-piano damping and muting */
} little_piano_ctrl;

/* Apply a model's voicing to a preset's controls.  The result is what the
 * Editor shows: selecting a model rewrites the 27 visible values, so the
 * preset values themselves carry the instrument, not a hidden multiplier. */
void little_piano_model_voice(int model, little_piano_ctrl *c);
/* Move already-voiced controls from one model to another by the difference of
 * their voicings, so the player's own edits survive a model change. */
void little_piano_model_shift(int from, int to, little_piano_ctrl *c);

enum {
  JO_MECH_KEY_DOWN = 0,
  JO_MECH_KEY_UP,
  JO_MECH_PEDAL_DOWN,
  JO_MECH_PEDAL_UP,
  JO_MECH_DAMPER_LIFT
};

void little_piano_init(float sr);
void little_piano_reset(void);
void little_piano_set_ctrl(const little_piano_ctrl *c);
void little_piano_set_diag(int mask);          /* JO_DIAG_* bits; JO_DIAG_ALL = normal */
void little_piano_set_sustain(int on);
void little_piano_note_on(int note, int vel);
void little_piano_note_off(int note);
void little_piano_all_off(void);
void little_piano_render(float *l, float *r, int n, const little_piano_ctrl *c);
int little_piano_voices(void);

#endif /* LITTLE_PIANO_ENGINE_H */
