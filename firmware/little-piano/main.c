/* Little Piano -- a non-sampled piano recording system for VIBE FM.
 *
 * Every note is three slightly detuned physical strings, struck by a nonlinear
 * hammer and surrounded by duplex, sympathetic, soundboard and cabinet modes.
 * The control flow publishes parameters as atomic ints (value x1000) and posts
 * notes to a one-writer / one-reader ring. The audio flow never logs, stores,
 * draws or lights. No samples, no IRs, no host calls from the DSP.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "vibe.h"
#include "vibe_dsp.h"
#include "vibe_gfx.h"
#include "little_piano_engine.h"
#include "little_piano_presets.h"

VIBE_PARALLEL_AUDIO

/* ---- parameters: ids are permanent, names may change ----------------------- */
/* The engine block P_CHARACTER .. P_FELT is contiguous and in exactly the same
 * order as little_piano_ctrl and the generated JO_PRESETS arrays. Do not reorder it. */
enum {
  P_PROGRAM = 0, P_OCTAVE, P_TRANSPOSE,
  P_ARP_ON, P_ARP_RATE, P_ARP_OCTAVE, P_DEMO_LOOP,
  P_MASTER, P_SUSTAIN,

  P_CHARACTER, P_HARDNESS, P_HAMMER_NOISE, P_HAMMER_ATTACK,
  P_BRIGHTNESS, P_DETUNE, P_DRIFT, P_DECAY, P_RELEASE,
  P_SYMPATHETIC, P_DUPLEX, P_DUPLEX_MS, P_SOUNDBOARD, P_CABINET,
  P_PEDAL_RES, P_MECH_LEVEL, P_KEY_NOISE, P_PEDAL_NOISE,
  P_DAMPER_NOISE, P_MIC, P_AMBIENCE, P_TAPE, P_COMPRESSION,
  P_WIDTH, P_INHARMONICITY, P_BODY, P_FELT,
  P_DIAG,
  P_MODEL,

  P_COUNT
};

static const char *const ON_OFF[] = { "OFF", "ON" };
static const char *const ARP_RATES[] = { "1/4", "1/8", "1/12", "1/16", "1/24", "1/32", "1/48", "1/64" };
static const char *const MIC_POS[] = { "Close", "Jazz", "Floor", "Vintage", "Ambience" };
static const char *const BODY_TYPES[] = { "Grand", "Upright", "Tack", "Saloon", "Honky", "Felt", "Tape" };
static const char *const PRESET_NAMES[] = {
  "Home Grand", "Concert Grand", "Jazz Grand", "Studio Grand",
  "Upright", "Tack Piano", "Saloon Piano", "Honky Tonk",
  "Felt Piano", "Tape Piano", "Close Mic", "Warm Room",
  "Deep Sustain", "Upright Mono", "Saloon Honky", "Ambient Grand"
};
static const char *const MODEL_NAMES[JO_MODEL_COUNT] = {
  "Steinway D Hamburg", "Steinway D New York", "Steinway B", "Steinway O",
  "Bosendorfer 290", "Bosendorfer 225", "Yamaha CFX", "Yamaha C7",
  "Yamaha S6X", "Yamaha U3", "Fazioli F308", "Fazioli F278",
  "Bechstein D282", "Bechstein C234", "Bluethner Model 1",
  "Mason Hamlin CC", "Kawai SK-EX", "Baldwin SD10", "Petrof P284",
  "Grotrian Concert Royal"
};

#define PV(id, name, min, max, def, unit) { id, name, min, max, def, unit, 0, 0 }
#define PE(id, name, min, max, def, unit, steps, choices) { id, name, min, max, def, unit, steps, choices }

static const vibe_param PARAMS[P_COUNT] = {
  PE("program", "Preset", 0, 15, 0, "", 16, PRESET_NAMES),
  PV("octave", "Octave", -2, 2, 0, "oct"),
  PV("transpose", "Transpose", -12, 12, 0, "st"),
  PE("arp_on", "Arpeggiator", 0, 1, 0, "", 2, ON_OFF),
  PE("arp_rate", "Arp Rate", 1, 8, 4, "", 8, ARP_RATES),
  PV("arp_octave", "Arp Octave", -1, 1, 0, "oct"),
  PE("demo_loop", "Demo Loop", 0, 1, 1, "", 2, ON_OFF),
  PV("master", "Master", 0, 1.4f, 0.90f, ""),
  PE("jo_sustain", "Sustain", 0, 1, 0, "", 2, ON_OFF),

  PV("jo_character", "Character", 0, 1, 0.36f, ""),
  PV("jo_hardness", "Hammer Hard", 0, 1, 0.42f, ""),
  PV("jo_hammer_noise", "Strike Noise", 0, 1, 0.42f, ""),
  PV("jo_hammer_attack", "Attack", 0, 1, 0.55f, ""),
  PV("jo_brightness", "Brightness", 0, 1, 0.50f, ""),
  PV("jo_detune", "Unison", 0, 4, 1.0f, "ct"),
  PV("jo_drift", "Note Drift", 0, 1, 0.55f, ""),
  PV("jo_decay", "Decay", 0, 1, 0.62f, ""),
  PV("jo_release", "Release", 0, 1, 0.70f, ""),
  PV("jo_sympathetic", "Sympathetic", 0, 1, 0.50f, ""),
  PV("jo_duplex", "Duplex", 0, 1, 0.34f, ""),
  PV("jo_duplex_ms", "Duplex Time", 6, 25, 14.0f, "ms"),
  PV("jo_soundboard", "Soundboard", 0, 1, 0.55f, ""),
  PV("jo_cabinet", "Cabinet", 0, 1, 0.35f, ""),
  PV("jo_pedal_res", "Pedal Body", 0, 1, 0.45f, ""),
  PV("jo_mech_level", "Mechanics", 0, 1, 0.12f, ""),
  PV("jo_key_noise", "Key Noise", 0, 1, 0.50f, ""),
  PV("jo_pedal_noise", "Pedal Noise", 0, 1, 0.45f, ""),
  PV("jo_damper_noise", "Damper Lift", 0, 1, 0.38f, ""),
  PE("jo_mic", "Mic Position", 0, 4, 1, "", 5, MIC_POS),
  PV("jo_ambience", "Ambience", 0, 1, 0.16f, ""),
  PV("jo_tape", "Tape", 0, 1, 0.0f, ""),
  PV("jo_compression", "Compression", 0, 1, 0.20f, ""),
  PV("jo_width", "Width", 0, 1.4f, 0.85f, ""),
  PV("jo_inharmonicity", "Inharmonic", 0, 1, 0.18f, ""),
  PE("jo_body", "Body", 0, 6, 0, "", 7, BODY_TYPES),
  PV("jo_felt", "Felt", 0, 1, 0.0f, ""),
  PV("jo_diag", "Diag Mask", 0, 31, 31, ""),
  PE("jo_model", "Piano Model", 0, JO_MODEL_COUNT - 1, 0, "", JO_MODEL_COUNT, MODEL_NAMES)
};

#define GROUP(tab, card) tab " · " card
static const char *const GROUPS[P_COUNT] = {
  GROUP("PRESETS", "PRESETS"), GROUP("PERFORMANCE", "PERFORMANCE"), GROUP("PERFORMANCE", "PERFORMANCE"),
  GROUP("PERFORMANCE", "PERFORMANCE"), GROUP("PERFORMANCE", "PERFORMANCE"), GROUP("PERFORMANCE", "PERFORMANCE"),
  GROUP("OUTPUT", "OUTPUT"), GROUP("PERFORMANCE", "PERFORMANCE"),

  GROUP("CHARACTER", "CHARACTER"), GROUP("HAMMER", "HAMMER"), GROUP("HAMMER", "HAMMER"),
  GROUP("HAMMER", "HAMMER"), GROUP("STRINGS", "STRINGS"), GROUP("STRINGS", "STRINGS"),
  GROUP("STRINGS", "STRINGS"), GROUP("STRINGS", "STRINGS"), GROUP("STRINGS", "STRINGS"),
  GROUP("RESONANCE", "RESONANCE"), GROUP("RESONANCE", "RESONANCE"), GROUP("RESONANCE", "RESONANCE"),
  GROUP("RESONANCE", "RESONANCE"), GROUP("RESONANCE", "RESONANCE"), GROUP("RESONANCE", "RESONANCE"),
  GROUP("MECHANICS", "MECHANICS"), GROUP("MECHANICS", "MECHANICS"), GROUP("MECHANICS", "MECHANICS"),
  GROUP("MECHANICS", "MECHANICS"), GROUP("MICS", "MICS"), GROUP("MICS", "MICS"),
  GROUP("OUTPUT", "OUTPUT"), GROUP("OUTPUT", "OUTPUT"), GROUP("OUTPUT", "OUTPUT"),
  GROUP("STRINGS", "STRINGS"), GROUP("STRINGS", "STRINGS"), GROUP("MICS", "MICS"), GROUP("STRINGS", "STRINGS"),
  GROUP("OUTPUT", "OUTPUT"), GROUP("PRESETS", "MODELS")
};

static const vibe_card CARDS[] = {
  { "PRESETS", 12, "16 factory presets; pads audition a note and choose a preset" },
  { "MODELS", 6, "20 piano voicings with individual board profiles and instrument character" },
  { "PERFORMANCE", 6, "keys, pads, arpeggiator, sustain and the built-in demo" },
  { "CHARACTER", 6, "one macro from Subdued to Agitated: hammer, resonance, mic and compression" },
  { "HAMMER", 6, "felt hardness, strike noise and attack shape" },
  { "STRINGS", 6, "three detuned strings, note drift, decay and body stiffness" },
  { "RESONANCE", 6, "duplex sparkle, sympathetic strings, soundboard and cabinet" },
  { "MECHANICS", 6, "pedal thump, key down/up and damper lift at about -40 dB" },
  { "MICS", 6, "Close, Jazz, Floor, Vintage Mono and Ambience virtual microphones" },
  { "OUTPUT", 7, "tape colour, room, compression, stereo width, master and the layer-audition mask" }
};
#define CARD_COUNT ((int)(sizeof CARDS / sizeof CARDS[0]))

/* ---- atomic parameter snapshots and the note ring -------------------------- */
static volatile int g_params[P_COUNT];
static float ui_vals[P_COUNT];
static int applying;
static int voice_model;   /* model whose voicing is baked into ui_vals */
static volatile int sustain_manual, sustain_midi, sustain_pedal, sustain_demo;

static int aget(const volatile int *p) { return __atomic_load_n(p, __ATOMIC_ACQUIRE); }
static void aset(volatile int *p, int v) { __atomic_store_n(p, v, __ATOMIC_RELEASE); }
static int scaled(float v) { return (int)(v * 1000.0f + (v >= 0.0f ? 0.5f : -0.5f)); }
static float q1000(int v) { return (float)v * 0.001f; }

#define QN 64
enum { Q_OFF = 0, Q_NOTE_ON = 1, Q_NOTE_OFF = 2, Q_ALL_OFF = 3 };
static volatile unsigned char q_type[QN], q_note[QN], q_vel[QN];
static volatile unsigned int qw, qr;

static void post_note(int type, int note, int vel)
{
  unsigned int w, r;
  VIBE_ACQUIRE();
  r = qr; w = qw;
  if (w - r >= QN) { VIBE_RELEASE(); return; }
  q_note[w % QN] = (unsigned char)(note & 127);
  q_vel[w % QN] = (unsigned char)(vel & 127);
  q_type[w % QN] = (unsigned char)type;
  VIBE_RELEASE();
  qw = w + 1;
}

static void post_all_off(void) { post_note(Q_ALL_OFF, 0, 0); }

/* ---- interface state ------------------------------------------------------ */
enum { UI_SOUND, UI_ENV, UI_LFO, UI_ARP, UI_FX, UI_SEQ, UI_PRESETS, UI_N };
static const char *const PAGE_NAMES[UI_N] = { "SOUND", "ENV", "LFO", "ARP", "FX", "SEQ", "PRESETS" };
static const char *const F_LABELS[6] = { "VIEW", "PREV", "DEMO", "NEXT", "HELP", "SAVE" };
static int ui_page, help;
static const char *preset_name = "Home Grand";
static volatile int meter_x1000;
static volatile int demo_cmd, demo_playing;
static int status_pending;
static char status[192];

static const char *const HELP[] = {
  "KEYS / MIDI", "play the non-sampled piano; CC64 or the pedal is the damper",
  "PADS 1-16", "audition a note and choose one of the 16 factory presets",
  "K1 - K6", "SOUND ENV LFO ARP FX SEQ",
  "ENC 1 - 4", "the four values on the open page",
  "ENC A / B", "change view / on PRESETS, B selects piano model",
  "F1 / F6", "next view / save state to the project",
  "F2 / F4", "previous / next preset",
  "F3 / PLAY", "start or stop the built-in demo",
  "F5 / HOME", "controls overview; HOME again closes it",
  "PRESETS VIEW", "start here: DATA wheel picks a preset, ENTER opens SOUND",
  "DATA+ENTER", "FOCUS on the six pages: turn DATA, press ENTER",
  "RETURN", "back to the PRESETS start page",
  "REC", "panic: all notes off, demo stopped",
  "EDITOR", "presets, piano controls, mic positions and character"
};
#define HELP_PAIRS ((int)(sizeof HELP / sizeof HELP[0]) / 2)

static void append_text(char *dst, int *n, const char *s)
{
  while (*s && *n < 160) dst[(*n)++] = *s++;
  dst[*n] = 0;
}

static void append_number(char *dst, int *n, int v)
{
  char tmp[16];
  int i = 0, neg = v < 0;
  unsigned int x = neg ? (unsigned int)(-v) : (unsigned int)v;
  if (x == 0) tmp[i++] = '0';
  while (x) { tmp[i++] = (char)('0' + x % 10); x /= 10; }
  if (neg) tmp[i++] = '-';
  while (i > 0) dst[(*n)++] = tmp[--i];
  dst[*n] = 0;
}

static int page_param(int page, int slot)
{
  static const int ids[UI_N][4] = {
    { P_CHARACTER, P_HARDNESS, P_HAMMER_NOISE, P_BRIGHTNESS },
    { P_HAMMER_ATTACK, P_DECAY, P_RELEASE, P_FELT },
    { P_DETUNE, P_DRIFT, P_DUPLEX, P_DUPLEX_MS },
    { P_ARP_ON, P_ARP_RATE, P_ARP_OCTAVE, P_PROGRAM },
    { P_SYMPATHETIC, P_SOUNDBOARD, P_CABINET, P_PEDAL_RES },
    { P_MIC, P_AMBIENCE, P_TAPE, P_COMPRESSION },
    { P_PROGRAM, P_PROGRAM, P_PROGRAM, P_PROGRAM }
  };
  return ids[page][slot];
}

/* set_param and apply_program call each other, so set_param comes first here. */
static void set_param(int id, float v);
static int program_slot(void);

/* Bake the selected piano model into the 27 preset controls.  A preset starts
 * from its factory values and then the current model's offset is added.
 * Changing models later only shifts the controls by the difference, so the
 * player's edits on top of the preset survive. */
static void read_voice(little_piano_ctrl *c)
{
  float *v = (float *)c;   /* little_piano_ctrl is in JO_PRESETS value order */
  int i;
  for (i = 0; i < JO_CTRL_COUNT; i++) v[i] = ui_vals[P_CHARACTER + i];
}

static void write_voice(const little_piano_ctrl *c)
{
  const float *v = (const float *)c;
  int i;
  applying = 1;
  for (i = 0; i < JO_CTRL_COUNT; i++)
    set_param(P_CHARACTER + i, v[i]);
  applying = 0;
}

static void apply_voice(int slot)
{
  little_piano_ctrl c;
  float *v = (float *)&c;
  int i, model;
  if (slot < 0) slot = 0;
  if (slot >= JO_PRESET_COUNT) slot = JO_PRESET_COUNT - 1;
  for (i = 0; i < JO_CTRL_COUNT; i++) v[i] = JO_PRESETS[slot].v[i];
  model = (int)(q1000(aget(&g_params[P_MODEL])) + 0.5f);
  little_piano_model_voice(model, &c);
  write_voice(&c);
  voice_model = model;
}

static void apply_program(int slot)
{
  if (slot < 0) slot = 0;
  if (slot >= JO_PRESET_COUNT) slot = JO_PRESET_COUNT - 1;
  applying = 1;
  set_param(P_PROGRAM, (float)slot);
  applying = 0;
  apply_voice(slot);
  preset_name = JO_PRESETS[slot].name;
  status_pending = 1;
}

static void set_param(int id, float v)
{
  int old;
  if (id < 0 || id >= P_COUNT) return;
  v = vd_clamp(v, PARAMS[id].min, PARAMS[id].max);
  if (PARAMS[id].steps > 1) {
    int k = (int)(v + 0.5f);
    if (k < 0) k = 0;
    if (k >= PARAMS[id].steps) k = PARAMS[id].steps - 1;
    v = (float)k + PARAMS[id].min;
  }
  old = aget(&g_params[id]);
  ui_vals[id] = v;
  aset(&g_params[id], scaled(v));
  vibe_param_set(id, v);

  if (id == P_SUSTAIN) aset(&sustain_manual, v >= 0.5f ? 1 : 0);
  if (id == P_DIAG) little_piano_set_diag((int)(v + 0.5f));
  if (id == P_MODEL) {
    int model = (int)(v + 0.5f);
    little_piano_set_model(model);
    if (!applying) {
      little_piano_ctrl c;
      read_voice(&c);
      little_piano_model_shift(voice_model, model, &c);
      write_voice(&c);
      voice_model = model;
    }
  }
  if (!applying && id == P_PROGRAM) apply_program((int)(v + 0.5f));
  else if (!applying && (id == P_OCTAVE || id == P_TRANSPOSE) && old != scaled(v)) post_all_off();
  if (id == P_PROGRAM) status_pending = 1;
}

static void nudge(int id, float d)
{
  float step = PARAMS[id].steps > 1 ? 1.0f : (PARAMS[id].max - PARAMS[id].min) / 100.0f;
  if (PARAMS[id].max - PARAMS[id].min <= 4.0f) step = 0.05f;
  set_param(id, ui_vals[id] + d * step);
}

static int program_slot(void)
{
  int slot = (int)(q1000(aget(&g_params[P_PROGRAM])) + 0.5f);
  if (slot < 0) slot = 0;
  if (slot >= JO_PRESET_COUNT) slot = JO_PRESET_COUNT - 1;
  return slot;
}

static void step_program(int d)
{
  int slot = program_slot() + d;
  slot %= JO_PRESET_COUNT;
  if (slot < 0) slot += JO_PRESET_COUNT;
  set_param(P_PROGRAM, (float)slot);
}

/* ---- state ---------------------------------------------------------------- */
static void store_state(void)
{
  int32_t buf[P_COUNT];
  int i;
  for (i = 0; i < P_COUNT; i++) buf[i] = (int32_t)aget(&g_params[i]);
  vibe_store_write("little-piano-state", buf, (int)sizeof buf);
  status_pending = 1;
}

static void load_state(void)
{
  int32_t buf[P_COUNT];
  int n = vibe_store_read("little-piano-state", buf, (int)sizeof buf);
  int count = n / (int)sizeof(int32_t);
  int i;
  if (n <= 0 || count > P_COUNT) return;
  for (i = 0; i < count; i++) {
    float v = (float)buf[i] * 0.001f;
    if (v < PARAMS[i].min || v > PARAMS[i].max) return;
  }
  applying = 1;
  for (i = 0; i < count; i++) {
    float v = (float)buf[i] * 0.001f;
    if (PARAMS[i].steps > 1) {
      int k = (int)(v + 0.5f);
      if (k < 0) k = 0;
      if (k >= PARAMS[i].steps) k = PARAMS[i].steps - 1;
      v = (float)k + PARAMS[i].min;
    }
    ui_vals[i] = v;
    aset(&g_params[i], scaled(v));
    vibe_param_set(i, v);
    if (i == P_SUSTAIN) aset(&sustain_manual, v >= 0.5f ? 1 : 0);
    if (i == P_DIAG) little_piano_set_diag((int)(v + 0.5f));
    if (i == P_MODEL) {
      voice_model = (int)(v + 0.5f);
      little_piano_set_model(voice_model);
    }
  }
  applying = 0;
  {
    int slot = (int)(q1000(aget(&g_params[P_PROGRAM])) + 0.5f);
    if (slot < 0) slot = 0;
    if (slot >= JO_PRESET_COUNT) slot = JO_PRESET_COUNT - 1;
    preset_name = JO_PRESETS[slot].name;
  }
  status_pending = 1;
}

/* ---- demo ----------------------------------------------------------------- */
/* note < 0: -1 = pedal down, -2 = pedal up, -3 = all notes off. */
typedef struct { int t_ms, note, vel; } demo_step;
static const demo_step DEMO[] = {
  {    0, 48, 102 }, {    0, 55, 88 }, {    0, 60, 82 }, {    0, 64, 74 },
  {  120, -1,   0 },
  {  700, 48,   0 }, {  700, 55,   0 }, {  700, 60,   0 }, {  700, 64,   0 },
  {  780, 53,  98 }, {  780, 60,  86 }, {  780, 65,  78 }, {  780, 69,  72 },
  { 1500, 53,   0 }, { 1500, 60,   0 }, { 1500, 65,   0 }, { 1500, 69,   0 },
  { 1580, 50,  96 }, { 1580, 57,  88 }, { 1580, 62,  80 }, { 1580, 67,  72 },
  { 2300, 50,   0 }, { 2300, 57,   0 }, { 2300, 62,   0 }, { 2300, 67,   0 },
  { 2380, 55,  94 }, { 2380, 62,  86 }, { 2380, 67,  78 }, { 2380, 72,  70 },
  { 3100, 55,   0 }, { 3100, 62,   0 }, { 3100, 67,   0 }, { 3100, 72,   0 },
  { 3180, 48, 100 }, { 3180, 55,  90 }, { 3180, 60,  82 }, { 3180, 64,  76 },
  { 3900, 48,   0 }, { 3900, 55,   0 }, { 3900, 60,   0 }, { 3900, 64,   0 },
  { 3980, 57,  96 }, { 3980, 64,  86 }, { 3980, 69,  78 }, { 3980, 76,  70 },
  { 4700, 57,   0 }, { 4700, 64,   0 }, { 4700, 69,   0 }, { 4700, 76,   0 },
  { 4780, 53,  96 }, { 4780, 60,  86 }, { 4780, 65,  78 }, { 4780, 72,  70 },
  { 5500, 53,   0 }, { 5500, 60,   0 }, { 5500, 65,   0 }, { 5500, 72,   0 },
  { 5580, 50,  96 }, { 5580, 62,  88 }, { 5580, 71,  78 },
  { 6300, 50,   0 }, { 6300, 62,   0 }, { 6300, 71,   0 },
  { 6380, 48,  92 }, { 6380, 55,  84 }, { 6380, 60,  76 }, { 6380, 64,  68 },
  { 7100, -2,   0 }, { 7150, -3,   0 }
};
#define DEMO_COUNT ((int)(sizeof DEMO / sizeof DEMO[0]))

static void toggle_demo(void)
{
  int playing = __atomic_load_n(&demo_playing, __ATOMIC_ACQUIRE);
  __atomic_store_n(&demo_cmd, playing ? 2 : 1, __ATOMIC_RELEASE);
}

static void stop_demo(void)
{
  __atomic_store_n(&demo_cmd, 2, __ATOMIC_RELEASE);
}

/* ---- audio control snapshots ---------------------------------------------- */
static float AUDIO_SR = 48000.0f;
static little_piano_ctrl JC;

static void fill_controls(void)
{
  JC.character = q1000(aget(&g_params[P_CHARACTER]));
  JC.hardness = q1000(aget(&g_params[P_HARDNESS]));
  JC.hammer_noise = q1000(aget(&g_params[P_HAMMER_NOISE]));
  JC.hammer_attack = q1000(aget(&g_params[P_HAMMER_ATTACK]));
  JC.brightness = q1000(aget(&g_params[P_BRIGHTNESS]));
  JC.detune = q1000(aget(&g_params[P_DETUNE]));
  JC.drift = q1000(aget(&g_params[P_DRIFT]));
  JC.decay = q1000(aget(&g_params[P_DECAY]));
  JC.release = q1000(aget(&g_params[P_RELEASE]));
  JC.sympathetic = q1000(aget(&g_params[P_SYMPATHETIC]));
  JC.duplex = q1000(aget(&g_params[P_DUPLEX]));
  JC.duplex_ms = q1000(aget(&g_params[P_DUPLEX_MS]));
  JC.soundboard = q1000(aget(&g_params[P_SOUNDBOARD]));
  JC.cabinet = q1000(aget(&g_params[P_CABINET]));
  JC.pedal_res = q1000(aget(&g_params[P_PEDAL_RES]));
  JC.mech_level = q1000(aget(&g_params[P_MECH_LEVEL]));
  JC.key_noise = q1000(aget(&g_params[P_KEY_NOISE]));
  JC.pedal_noise = q1000(aget(&g_params[P_PEDAL_NOISE]));
  JC.damper_noise = q1000(aget(&g_params[P_DAMPER_NOISE]));
  JC.mic = q1000(aget(&g_params[P_MIC]));
  JC.ambience = q1000(aget(&g_params[P_AMBIENCE]));
  JC.tape = q1000(aget(&g_params[P_TAPE]));
  JC.compression = q1000(aget(&g_params[P_COMPRESSION]));
  JC.width = q1000(aget(&g_params[P_WIDTH]));
  JC.inharmonicity = q1000(aget(&g_params[P_INHARMONICITY]));
  JC.body = q1000(aget(&g_params[P_BODY]));
  JC.felt = q1000(aget(&g_params[P_FELT]));

  /* Publish before the note queue is drained: note_on() uses the engine's
   * current controls, not the values held in the control flow. */
  little_piano_set_ctrl(&JC);
  little_piano_set_sustain(aget(&sustain_manual) || aget(&sustain_midi) ||
                     aget(&sustain_pedal) || aget(&sustain_demo));
}

static int note_shift;

static int shifted_note(int note)
{
  note += note_shift;
  if (note < 0) note = 0;
  if (note > 127) note = 127;
  return note;
}

static void engine_note_off(int note);

static void engine_note_on(int note, int vel)
{
  if (vel <= 0) { engine_note_off(note); return; }
  little_piano_note_on(shifted_note(note), vel);
}

static void engine_note_off(int note)
{
  little_piano_note_off(shifted_note(note));
}

static void engine_all_off(void)
{
  little_piano_all_off();
}

/* ---- arpeggiator and demo state, audio flow only -------------------------- */
static unsigned char held[128], held_vel[128];
static int arp_cursor, arp_current;
static float arp_phase, demo_phase;
static int demo_index;

static void drain_queue(void)
{
  unsigned int t = qr, end = qw;
  VIBE_ACQUIRE();
  while (t != end) {
    int type = q_type[t % QN], note = q_note[t % QN], vel = q_vel[t % QN];
    if (type == Q_ALL_OFF) {
      int k;
      for (k = 0; k < 128; k++) held[k] = 0;
      engine_all_off();
      arp_current = -1;
    } else if (type == Q_NOTE_ON) {
      if (note < 128) { held[note & 127] = 1; held_vel[note & 127] = (unsigned char)(vel & 127); }
      if (!aget(&g_params[P_ARP_ON])) engine_note_on(note, vel);
    } else if (type == Q_NOTE_OFF) {
      if (note < 128) held[note & 127] = 0;
      if (!aget(&g_params[P_ARP_ON])) engine_note_off(note);
    }
    t++;
  }
  qr = t;
  VIBE_RELEASE();
}

static void run_arp(int frames)
{
  static const unsigned char order[12] = { 0, 4, 7, 11, 4, 0, 7, 4, 11, 7, 4, 0 };
  int on = aget(&g_params[P_ARP_ON]) ? 1 : 0;
  int rate = aget(&g_params[P_ARP_RATE]);
  int oct = aget(&g_params[P_ARP_OCTAVE]);
  int base = -1, tries, k, found = -1;
  float bpm = 112.0f;
  const vibe_transport_info *tr = vibe_transport();
  float interval;

  if (!on) {
    if (arp_current >= 0) { engine_note_off(arp_current); arp_current = -1; }
    arp_phase = 0.0f;
    return;
  }
  if (tr && tr->bpm > 20.0f) bpm = tr->bpm;
  rate = vd_clamp((float)rate, 1.0f, 8.0f);
  interval = (60.0f / bpm) / (2.0f * rate);
  for (k = 0; k < 128; k++) if (held[k]) { base = k; break; }
  if (base < 0) {
    if (arp_current >= 0) { engine_note_off(arp_current); arp_current = -1; }
    return;
  }
  arp_phase += (float)frames / AUDIO_SR;
  while (arp_phase >= interval) {
    arp_phase -= interval;
    if (arp_current >= 0) engine_note_off(arp_current);
    for (tries = 0; tries < 12; tries++) {
      int step = order[(arp_cursor + tries) % 12];
      int cand = base + step + 12 * oct;
      if (cand >= 0 && cand <= 127 && held[cand & 127]) { found = cand; arp_cursor += tries + 1; break; }
    }
    if (found < 0) { found = base + 12 * oct; arp_cursor++; }
    if (found < 0) found = 0;
    if (found > 127) found = 127;
    engine_note_on(found, held_vel[found & 127] ? held_vel[found & 127] : 100);
    arp_current = found;
  }
}

static void run_demo(int frames)
{
  int cmd = __atomic_exchange_n(&demo_cmd, 0, __ATOMIC_ACQ_REL);
  int playing;
  if (cmd) {
    demo_index = 0;
    demo_phase = 0.0f;
    engine_all_off();
    __atomic_store_n(&sustain_demo, 0, __ATOMIC_RELEASE);
    playing = cmd == 1 ? 1 : 0;
    __atomic_store_n(&demo_playing, playing, __ATOMIC_RELEASE);
  }
  playing = __atomic_load_n(&demo_playing, __ATOMIC_ACQUIRE);
  if (!playing) return;

  while (demo_index < DEMO_COUNT && (float)DEMO[demo_index].t_ms * 0.001f <= demo_phase) {
    const demo_step *s = &DEMO[demo_index++];
    if (s->note >= 0) {
      if (s->vel) engine_note_on(s->note, s->vel);
      else engine_note_off(s->note);
    } else if (s->note == -1) {
      __atomic_store_n(&sustain_demo, 1, __ATOMIC_RELEASE);
    } else if (s->note == -2) {
      __atomic_store_n(&sustain_demo, 0, __ATOMIC_RELEASE);
    } else {
      engine_all_off();
    }
  }
  demo_phase += (float)frames / AUDIO_SR;
  if (demo_index >= DEMO_COUNT) {
    engine_all_off();
    __atomic_store_n(&sustain_demo, 0, __ATOMIC_RELEASE);
    demo_index = 0;
    demo_phase = 0.0f;
    if (!aget(&g_params[P_DEMO_LOOP]))
      __atomic_store_n(&demo_playing, 0, __ATOMIC_RELEASE);
  }
}

/* ---- the four VIBE callbacks ---------------------------------------------- */
void vibe_on_init(float sample_rate)
{
  int i;
  AUDIO_SR = sample_rate > 1000.0f ? sample_rate : 48000.0f;
  for (i = 0; i < P_COUNT; i++) {
    ui_vals[i] = PARAMS[i].def;
    aset(&g_params[i], scaled(PARAMS[i].def));
  }
  aset(&sustain_manual, 0);
  aset(&sustain_midi, 0);
  aset(&sustain_pedal, 0);
  aset(&sustain_demo, 0);

  little_piano_init(AUDIO_SR);
  little_piano_set_model((int)(q1000(aget(&g_params[P_MODEL])) + 0.5f));
  little_piano_set_diag((int)(q1000(aget(&g_params[P_DIAG])) + 0.5f));
  vibe_params(PARAMS, P_COUNT);
  vibe_param_groups(GROUPS);
  vibe_editor_cards(CARDS, CARD_COUNT);
  vibe_editor_accent(0xE0B25A);
  vibe_editor_tab_color("PRESETS", 0xE0B25A);
  vibe_editor_tab_color("PERFORMANCE", 0x7ED6A5);
  vibe_editor_tab_color("CHARACTER", 0xE88FB7);
  vibe_editor_tab_color("HAMMER", 0xE8A13A);
  vibe_editor_tab_color("STRINGS", 0xF07E6A);
  vibe_editor_tab_color("RESONANCE", 0x9C8CF0);
  vibe_editor_tab_color("MECHANICS", 0x65B7E8);
  vibe_editor_tab_color("MICS", 0xC0A0F0);
  vibe_editor_tab_color("OUTPUT", 0x65D69A);
  for (i = 0; i < P_COUNT; i++) {
    if (PARAMS[i].steps > 1) vibe_editor_control(i, VIBE_CTL_MENU);
    else if (PARAMS[i].max <= 1.0f) vibe_editor_control(i, VIBE_CTL_KNOB);
    else vibe_editor_control(i, VIBE_CTL_SLIDER);
  }
  vibe_editor_control(P_ARP_ON, VIBE_CTL_TOGGLE);
  vibe_editor_control(P_DEMO_LOOP, VIBE_CTL_TOGGLE);
  vibe_editor_control(P_SUSTAIN, VIBE_CTL_TOGGLE);
  vibe_editor_control(P_CHARACTER, VIBE_CTL_SLIDER);
  vibe_editor_button("PRESETS", "DEMO", 903);
  vibe_editor_button("PRESETS", "PANIC", 901);
  vibe_editor_button("PRESETS", "SAVE", 902);
  vibe_editor_button("PRESETS", "PREV", 904);
  vibe_editor_button("PRESETS", "NEXT", 905);

  vibe_param_help(P_PROGRAM, "16 factory presets. The PRESETS view is the start page: turn DATA to choose, pads audition. F2/F4 steps presets.");
  vibe_param_help(P_MODEL, "Choose one of 20 piano voicings. It shifts this preset's 27 values by the model's offset; your edits stay.");
  vibe_param_help(P_SUSTAIN, "Latched sustain. CC64 and the rear PEDAL jack override this switch while held.");
  vibe_param_help(P_CHARACTER, "Subdued to Agitated. Changes hammer hardness, resonance, brightness, mic and compression together.");
  vibe_param_help(P_HARDNESS, "Hammer felt. 0 is warm and round, 1 is bright, aggressive and metallic.");
  vibe_param_help(P_DETUNE, "Unison spread in cents around -1, 0 and +1. Higher values sound honky-tonk.");
  vibe_param_help(P_DRIFT, "Random per-note detuning up to +-0.5 cents so repeated notes are not identical.");
  vibe_param_help(P_DUPLEX_MS, "Speaking-length feedback delay from 6 to 25 ms. Short is airy, long is glassy.");
  vibe_param_help(P_SYMPATHETIC, "Ringing of undamped strings. Most alive with the sustain pedal down.");
  vibe_param_help(P_SOUNDBOARD, "Excite the 95, 180, 320, 640 and 1250 Hz soundboard modes.");
  vibe_param_help(P_MECH_LEVEL, "Master level of pedal thumps, key noise and damper lift. 0.12 is roughly -40 dB.");
  vibe_param_help(P_MIC, "Virtual microphone: Close, Jazz, Floor, Vintage Mono or Ambience.");
  vibe_param_help(P_TAPE, "Tape saturation and bandwidth loss; the Tape Piano preset uses it fully.");
  vibe_param_help(P_DIAG, "Layer mask: 0 bare strings, 20 natural, 31 all. Bits: 1 duplex, 2 sympathetic, 4 soundboard, 8 mechanics, 16 mic/room.");

  apply_program(0);
  load_state();

  vibe_notes(VIBE_NOTES);
  vibe_keys_octave(1);   /* leftmost VIBE key is C3 / MIDI 48 */
  vf_mode(VF_ALWAYS);
  vf_clicks(1);
  vf_set_focus(P_CHARACTER);

  qw = qr = 0;
  arp_cursor = 0;
  arp_current = -1;
  arp_phase = 0.0f;
  demo_index = 0;
  demo_phase = 0.0f;
  __atomic_store_n(&demo_cmd, 0, __ATOMIC_RELEASE);
  __atomic_store_n(&demo_playing, 0, __ATOMIC_RELEASE);
  __atomic_store_n(&meter_x1000, 0, __ATOMIC_RELEASE);
  ui_page = UI_PRESETS;
  help = 0;
  status_pending = 1;
}

static void handle_button(int id)
{
  if (id >= VB_K1 && id <= VB_K6) {
    ui_page = id - VB_K1;
    help = 0;
    return;
  }
  switch (id) {
    case VB_F1: ui_page = (ui_page + 1) % UI_N; help = 0; break;
    case VB_F2: step_program(-1); break;
    case VB_F3: case VB_PLAY: toggle_demo(); break;
    case VB_F4: step_program(1); break;
    case VB_F5: case VB_HOME: help = !help; break;
    case VB_F6: store_state(); break;
    case VB_RETURN: if (help) help = 0; else ui_page = UI_PRESETS; break;
    case VB_ENTER: case VB_DATA_PUSH:
      if (ui_page == UI_PRESETS) { ui_page = UI_SOUND; help = 0; }
      break;
    case VB_REC: stop_demo(); post_all_off(); break;
    case VB_STOP: stop_demo(); post_all_off(); break;
    default: break;
  }
}

static void select_pad(int pad)
{
  int slot = pad & 15;
  if (slot >= JO_PRESET_COUNT) slot = JO_PRESET_COUNT - 1;
  set_param(P_PROGRAM, (float)slot);
}

static void handle_editor(const uint8_t *bytes, int n)
{
  if (!bytes || n < 1) return;
  switch (bytes[0]) {
    case 0x20: status_pending = 1; break;
    case 0x21: store_state(); break;
    case 0x22: stop_demo(); post_all_off(); break;
    case 0x23: toggle_demo(); break;
    case 0x24: post_all_off(); break;
    case 0x30:
      set_param(P_SUSTAIN, n >= 2 ? (bytes[1] ? 1.0f : 0.0f)
                                  : (ui_vals[P_SUSTAIN] >= 0.5f ? 0.0f : 1.0f));
      break;
    case 0x40:
      if (n >= 2) set_param(P_PROGRAM, (float)bytes[1]);
      break;
    case 0x50:
      if (n >= 3) post_note(bytes[2] ? Q_NOTE_ON : Q_NOTE_OFF, bytes[1], bytes[2]);
      break;
    case 0x60:                       /* diagnostic layer mask (editor only) */
      if (n >= 2) little_piano_set_diag(bytes[1]);
      break;
    default: break;
  }
}

void vibe_on_event(const vibe_event *e)
{
  int id = -1, r;
  if (!e) return;
  r = vf_event(e, &id);                 /* FOCUS always gets the first look */
  if (r == VF_CHANGED && id >= 0 && id < P_COUNT) { set_param(id, ui_vals[id]); return; }
  if (r == VF_PRESS) {
    if (id >= VB_F1 && id <= VB_K6) handle_button(id);
    else if (id == 900) toggle_demo();
    else if (id == 901) { stop_demo(); post_all_off(); }
    else if (id == 902) store_state();
    else if (id == 903) step_program(-1);
    else if (id == 904 || id == 905) step_program(1);
    return;
  }
  if (r == VF_MOVED) return;

  if (e->type == VIBE_EV_NOTE) {
    post_note(e->down ? Q_NOTE_ON : Q_NOTE_OFF, (int)e->id, (int)(e->value * 127.0f + 0.5f));
    return;
  }
  if (e->type == VIBE_EV_PAD) {
    int pad = (int)e->id & 15;
    if (e->down) select_pad(pad);
    post_note(e->down ? Q_NOTE_ON : Q_NOTE_OFF, 48 + pad, e->down ? 104 : 0);
    return;
  }
  if (e->type == VIBE_EV_PEDAL) {
    if (e->id == VIBE_PEDAL_SWITCH) aset(&sustain_pedal, e->down ? 1 : 0);
    return;
  }
  if (e->type == VIBE_EV_MIDI) {
    int st = e->midi[0] & 0xF0;
    if (st == 0xB0 && e->midi[1] == 64)
      aset(&sustain_midi, e->midi[2] >= 64 ? 1 : 0);
    return;
  }
  if (e->type == VIBE_EV_PARAM) { set_param((int)e->id, e->value); return; }
  if (e->type == VIBE_EV_EDITOR_DATA) { handle_editor(vibe_editor_data(), (int)e->value); return; }
  if (e->type == VIBE_EV_EDITOR) {
    switch ((int)e->id) {
      case 901: stop_demo(); post_all_off(); break;
      case 902: store_state(); break;
      case 903: toggle_demo(); break;
      case 904: step_program(-1); break;
      case 905: step_program(1); break;
      default: break;
    }
    return;
  }
  if (e->type == VIBE_EV_SAVE) { store_state(); return; }
  if (e->type == VIBE_EV_BUTTON) { if (e->down) handle_button((int)e->id); return; }
  if (e->type == VIBE_EV_ENCODER) {
    float d = e->value;
    if (d == 0.0f) return;
    if (e->id == VE_A) { ui_page = (ui_page + (d > 0 ? 1 : UI_N - 1)) % UI_N; help = 0; return; }
    if (e->id == VE_B) {
      if (ui_page == UI_PRESETS) nudge(P_MODEL, d > 0 ? 1.0f : -1.0f);
      else step_program(d > 0 ? 1 : -1);
      return;
    }
    if (e->id == VE_DATA && ui_page == UI_PRESETS) { step_program(d > 0 ? 1 : -1); return; }
    if (e->id >= VE_1 && e->id <= VE_4) {
      if (ui_page == UI_PRESETS) return;
      nudge(page_param(ui_page, e->id - VE_1), d);
      return;
    }
  }
}

void vibe_on_audio(const float *in, float *out_l, float *out_r, int frames)
{
  int n = frames, i, oct, transpose;
  float master, peak = 0.0f;
  (void)in;

  if (n <= 0) return;
  if (n > VIBE_MAX_BLOCK) n = VIBE_MAX_BLOCK;

  fill_controls();
  oct = (int)(q1000(aget(&g_params[P_OCTAVE])) + (q1000(aget(&g_params[P_OCTAVE])) >= 0 ? 0.5f : -0.5f));
  transpose = (int)(q1000(aget(&g_params[P_TRANSPOSE])) + (q1000(aget(&g_params[P_TRANSPOSE])) >= 0 ? 0.5f : -0.5f));
  note_shift = oct * 12 + transpose;

  drain_queue();
  run_arp(n);
  run_demo(n);
  little_piano_render(out_l, out_r, n, &JC);

  master = q1000(aget(&g_params[P_MASTER]));
  for (i = 0; i < n; i++) {
    float l = out_l[i] * master, r = out_r[i] * master;
    l = vd_tanh(l * 0.86f) * 0.94f;
    r = vd_tanh(r * 0.86f) * 0.94f;
    if (vd_absf(l) < 1.0e-7f) l = 0.0f;
    if (vd_absf(r) < 1.0e-7f) r = 0.0f;
    out_l[i] = l;
    out_r[i] = r;
    peak = vd_maxf(peak, vd_maxf(vd_absf(l), vd_absf(r)));
  }
  for (i = n; i < frames; i++) { out_l[i] = 0.0f; out_r[i] = 0.0f; }
  __atomic_store_n(&meter_x1000, (int)(peak * 1000.0f), __ATOMIC_RELEASE);
}

static void format_value(int id, char *buf)
{
  float v = ui_vals[id];
  if (PARAMS[id].steps > 1) {
    int k = (int)(v + 0.5f) - (int)PARAMS[id].min;
    if (PARAMS[id].choices && k >= 0 && k < PARAMS[id].steps) {
      int i = 0;
      const char *s = PARAMS[id].choices[k];
      while (*s && i < 15) buf[i++] = *s++;
      buf[i] = 0;
      return;
    }
    vg_itoa((int)(v + 0.5f), buf);
    return;
  }
  vg_ftoa(v, PARAMS[id].max - PARAMS[id].min <= 4.0f ? 2 : 1, buf);
}

static void draw_preset_list(int slot)
{
  int i, n = 0;
  char line[80], num[8];
  static const uint32_t BG = 0x111319, PANEL = 0x1D222C, ACC = 0xE0B25A;
  static const uint32_t CREAM = 0xF2EEE6, MUTED = 0x8B96A5;

  append_text(line, &n, "PRESET ");
  append_number(line, &n, slot + 1);
  append_text(line, &n, " / 16");
  vg_text(JO_PRESETS[slot].name, 16, 62, VG_BIG, ACC, VG_LEFT);
  vg_text(line, 464, 66, VG_SMALL, MUTED, VG_RIGHT);
  n = 0;
  append_text(line, &n, "DATA: PRESET  |  B: MODEL ");
  append_text(line, &n, little_piano_model_name((int)(ui_vals[P_MODEL] + 0.5f)));
  vg_text(line, 16, 88, VG_SMALL, MUTED, VG_LEFT);

  for (i = 0; i < JO_PRESET_COUNT; i++) {
    int col = i / 8, row = i % 8;
    int x = col ? 248 : 16, y = 106 + row * 21;
    int on = i == slot;
    vg_round(x, y, 216, 18, 3, on ? ACC : PANEL);
    num[0] = 0;
    vg_itoa(i + 1, num);
    vg_text(num, x + 6, y + 2, VG_SMALL, on ? BG : MUTED, VG_LEFT);
    vg_text(JO_PRESETS[i].name, x + 34, y + 2, VG_SMALL, on ? BG : CREAM, VG_LEFT);
  }
}

void vibe_on_draw(uint16_t *fb)
{
  int i, slot, playing, voices;
  char val[4][20], line[64];
  static const uint32_t BG = 0x111319, PANEL = 0x1D222C, ACC = 0xE0B25A;
  static const uint32_t CREAM = 0xF2EEE6, MUTED = 0x8B96A5, GREEN = 0x65D69A;

  if (status_pending) {
    int n = 0;
    status[0] = 0;
    append_text(status, &n, "little-piano|");
    append_number(status, &n, (int)(q1000(aget(&g_params[P_PROGRAM])) + 0.5f));
    append_text(status, &n, "|");
    append_text(status, &n, preset_name ? preset_name : "");
    if (vibe_editor_post((const uint8_t *)status, n) >= 0) status_pending = 0;
  }

  vg_begin(fb);
  if (help) {
    vg_clear(BG);
    vf_begin();
    vf_enable(0);
    vf_end(ACC);
    vg_controls("Little Piano -- CONTROLS", HELP, HELP_PAIRS);
    return;
  }

  slot = program_slot();
  playing = __atomic_load_n(&demo_playing, __ATOMIC_ACQUIRE);
  /* DATA is a preset picker on the start page, so FOCUS stands down there. */
  vf_enable(ui_page != UI_PRESETS);
  vg_clear(BG);
  vg_rect(0, 0, 480, 9, ACC);
  vg_text("little-piano", 10, 15, VG_BOLD, CREAM, VG_LEFT);
  vg_text(PAGE_NAMES[ui_page], 468, 14, VG_BIG, ACC, VG_RIGHT);

  if (ui_page == UI_PRESETS) {
    draw_preset_list(slot);
  } else {
    voices = little_piano_voices();
    line[0] = 0;
    {
      int n = 0;
      append_text(line, &n, preset_name ? preset_name : "");
      append_text(line, &n, "  /  ");
      append_text(line, &n, aget(&sustain_manual) || aget(&sustain_midi) || aget(&sustain_pedal) || aget(&sustain_demo)
                               ? "SUSTAIN ON" : "SUSTAIN OFF");
    }
    vg_text(line, 10, 38, VG_SMALL, MUTED, VG_LEFT);
    vg_itoa(voices, val[0]);
    vg_text(val[0], 330, 38, VG_SMALL, MUTED, VG_LEFT);
    vg_text("VOICES", 365, 38, VG_SMALL, MUTED, VG_LEFT);
    if (playing) vg_text("DEMO", 420, 38, VG_SMALL, GREEN, VG_LEFT);

    for (i = 0; i < 4; i++) {
      int id = page_param(ui_page, i);
      int y = 56 + i * 47;
      float step = PARAMS[id].steps > 1 ? 1.0f
                                        : (PARAMS[id].max - PARAMS[id].min) / 100.0f;
      if (PARAMS[id].max - PARAMS[id].min <= 4.0f) step = 0.05f;
      vg_round(8, y, 464, 42, 5, PANEL);
      vg_text(PARAMS[id].name, 18, y + 3, VG_SMALL, MUTED, VG_LEFT);
      format_value(id, val[i]);
      vg_text(val[i], 460, y + 2, VG_BIG, CREAM, VG_RIGHT);
      vf_value(id, 8, y, 464, 42, &ui_vals[id], PARAMS[id].min, PARAMS[id].max, step);
    }

    vg_round(8, 244, 464, 26, 4, PANEL);
    {
      int level = aget(&meter_x1000);
      int w = level * 460 / 1000;
      if (w < 0) w = 0;
      if (w > 460) w = 460;
      vg_rect(10, 255, w, 4, GREEN);
    }
  }

  vg_round(8, 274, 82, 18, 3, PANEL);
  vg_text(playing ? "STOP DEMO" : "DEMO", 12, 275, VG_SMALL, CREAM, VG_LEFT);
  vg_round(96, 274, 82, 18, 3, PANEL);
  vg_text("PANIC", 100, 275, VG_SMALL, CREAM, VG_LEFT);
  vg_round(184, 274, 82, 18, 3, PANEL);
  vg_text("SAVE", 188, 275, VG_SMALL, CREAM, VG_LEFT);
  vg_round(272, 274, 82, 18, 3, PANEL);
  vg_text("< PRESET", 276, 275, VG_SMALL, CREAM, VG_LEFT);
  vg_round(360, 274, 112, 18, 3, PANEL);
  vg_text("PRESET >", 364, 275, VG_SMALL, CREAM, VG_LEFT);

  for (i = 0; i < 6; i++)
    vg_text(F_LABELS[i], 8 + i * 79, 297, VG_SMALL, MUTED, VG_LEFT);
  for (i = 0; i < 6; i++) {
    int on = i == ui_page;
    vg_round(4 + i * 79, 305, 76, 12, 3, on ? ACC : PANEL);
    vg_text(PAGE_NAMES[i], 8 + i * 79, 304, VG_SMALL, on ? BG : MUTED, VG_LEFT);
    vibe_led_button(VB_K1 + i, ACC, on ? 0.8f : 0.08f);
  }

  if (ui_page != UI_PRESETS) {
    vf_begin();
    for (i = 0; i < 4; i++) {
      int id = page_param(ui_page, i);
      float step = PARAMS[id].steps > 1 ? 1.0f
                                        : (PARAMS[id].max - PARAMS[id].min) / 100.0f;
      if (PARAMS[id].max - PARAMS[id].min <= 4.0f) step = 0.05f;
      vf_value(id, 8, 56 + i * 47, 464, 42, &ui_vals[id], PARAMS[id].min, PARAMS[id].max, step);
    }
    vf_button(900, 8, 274, 82, 18);
    vf_button(901, 96, 274, 82, 18);
    vf_button(902, 184, 274, 82, 18);
    vf_button(903, 272, 274, 82, 18);
    vf_button(904, 360, 274, 112, 18);
    for (i = 0; i < 6; i++) vf_key(VB_F1 + i, 8 + i * 79, 277, 76, 18);
    for (i = 0; i < 6; i++) vf_key(VB_K1 + i, 4 + i * 79, 304, 76, 14);
    vf_end(ACC);
  }

  for (i = 0; i < 16; i++)
    vibe_led_pad(i, ACC, i == slot ? 0.75f : 0.06f);
  for (i = 0; i < 6; i++) vibe_label(VB_F1 + i, F_LABELS[i]);
  for (i = 0; i < 6; i++) vibe_label(VB_K1 + i, PAGE_NAMES[i]);
  vibe_link_page(PAGE_NAMES[ui_page]);
  if (ui_page == UI_PRESETS) {
    vibe_link_encoder(VE_DATA, "Preset", JO_PRESETS[slot].name);
    vibe_link_encoder(VE_B, "Piano Model",
                      little_piano_model_name((int)(ui_vals[P_MODEL] + 0.5f)));
  } else {
    for (i = 0; i < 4; i++) {
      int id = page_param(ui_page, i);
      format_value(id, val[i]);
      vibe_link_encoder(VE_1 + i, PARAMS[id].name, val[i]);
    }
  }
}
