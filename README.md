# Little Piano

**Little Piano** is a non-sampled piano for VIBE FM. It models the mechanisms around the strings rather than playing back recordings: each key strikes three slightly detuned physical strings, and the result rings through duplex, sympathetic, soundboard and cabinet resonators, pedal/key mechanics, virtual microphones, tape, ambience and a gentle bus compressor.

The same firmware runs in the VIBE FM VST (VST3/AU/CLAP), the browser emulator and on VIBE FM hardware. There are no sample ROMs and no IRs — every sample is generated in DSP.

## Sound engine

Audio flow (`firmware/little-piano/little_piano_engine.c`):

1. **Hammer** — nonlinear felt strike; `Hammer Hardness` changes the noise burst, attack speed and brightness. Soft is warm/round/dark; hard is bright/aggressive/metallic.
2. **Strings** — three Karplus-Strong-style strings per note, detuned about −1 / 0 / +1 cents, with per-note random drift of ±0.5 cents, decay, felt damping and a light StifKarp-style allpass stiffness for stretched partials and sparkle.
3. **Aliquot and duplex resonance** — four high overtone modes plus a 6–25 ms lightly feedback-delayed copy of the string bus for sparkle, air and glassiness.
4. **Sympathetic resonance** — an 18-mode string bank that is strongly excited with the damper pedal down; without the pedal the piano sounds deliberately more synthetic.
5. **Soundboard and cabinet** — lightly excited 95, 180, 320, 640 and 1250 Hz modes plus two cabinet modes.
6. **Mechanics** — pedal thump, key down, key up and damper lift, with a master mechanics level around −40 dB by default.
7. **Microphones** — `Close`, `Jazz`, `Floor`, `Vintage Mono` and `Ambience` change bandwidth, presence, drive, room and stereo width.
8. **Output** — tape saturation/bandwidth, four-comb ambience, gentle compression and a soft limiter.

`Character` is an additive macro from **Subdued** to **Agitated**: it moves hammer hardness, strike noise, attack, brightness, resonance, mic position, ambience, tape and compression together without erasing fine edits.

## Playing

- 25 keys and MIDI notes play the piano; pads both audition a note and select a factory preset.
- CC64, the rear PEDAL jack and `Sustain` latch the dampers.
- Six house pages: SOUND · ENV · LFO · ARP · FX · SEQ. Encoders 1–4 edit the four values shown above F1–F6.
- F1/F6 next page/save, F2/F4 previous/next preset, F3/PLAY demo, F5/HOME controls overview, REC/STOP panic.
- DATA + ENTER reaches every displayed control via FOCUS.
- The custom Editor page adds a preset grid, Character slider, mic buttons and a **Diagnose** row. Firmware stays fully playable without it.

### Diagnosing the sound

The Editor's **Diagnose** row has three starting points:

- `BARE STRINGS` (`0x00`) — hammer + three strings only
- `NATURAL` (`0x14`) — strings + soundboard + mic, no duplex/sympathetic/mechanics/room
- `ALL ON` (`0x1F`) — the finished sound

Then switch layers back on one at a time: `Duplex` · `Sympathetic` · `Soundboard` · `Mechanics` · `Mic + Room`.

The masks are level-matched: `BARE STRINGS`, `NATURAL` and `ALL ON` sit within a few dB, so a change in tone is the layer you switched, not a volume jump. The mask is also the `jo_diag` parameter (0–31), so it works with the standard Editor and DAW automation too; the custom Editor highlights follow that value. Editor byte `0x60 <mask>` is still accepted. It is outside the 27 stored engine controls, so it does not change presets or saved sound.

### 16 factory presets

Home Grand · Concert Grand · Jazz Grand · Studio Grand · Upright · Tack Piano · Saloon Piano · Honky Tonk · Felt Piano · Tape Piano · Close Mic · Warm Room · Deep Sustain · Upright Mono · Saloon Honky · Ambient Grand

The upright, tack, saloon, honky-tonk, felt and tape presets use internal body variants that alter decay, tuning spread, brightness, hammer noise and resonance — no sample swaps.

### 20 piano models

Steinway D Hamburg · Steinway D New York · Steinway B · Steinway O · Bösendorfer 290 · Bösendorfer 225 · Yamaha CFX · Yamaha C7 · Yamaha S6X · Yamaha U3 · Fazioli F308 · Fazioli F278 · Bechstein D282 · Bechstein C234 · Blüthner Model 1 · Mason & Hamlin CC · Kawai SK-EX · Baldwin SD10 · Petrof P284 · Grotrian Concert Royal

The model is not a hidden tone control. Choosing one re-voices the current preset: it shifts that preset's 27 stored values (hammer hardness, strike noise, brightness, unison spread, inharmonicity, duplex, sympathetic resonance and pedal body), so the sliders in the Editor move and the instrument can be saved with the preset. Switching models applies only the difference between the two voicings, so edits made on top of the preset are kept. The model also selects its own board fingerprint (50 body modes, bridge coupling, board Q and radiation weight).

## Building

Windows:

```powershell
./scripts/build.ps1
```

macOS/Linux:

```sh
sh scripts/build.sh
```

This runs the vendored SDK build and produces `sdk/build/little-piano.wasm`, `sdk/build/little-piano.json`, `sdk/build/little-piano.png`, the Editor page and `sdk/build/little-piano.zip`. Licences and the cheat sheet are added by `scripts/package.py`. The firmware id comes from the folder name `firmware/little-piano`.

Regenerate the generated files when editing presets or art:

```sh
python tools/make_presets.py
python tools/make_art.py
```

## Testing

```sh
node sdk/tools/vibe-check.mjs sdk/build/little-piano.wasm --manifest firmware/little-piano/firmware.json
node sdk/tools/wasmtest.mjs sdk/build/little-piano.wasm firmware/little-piano/wasmtest.json out/
```

`wasmtest.json` exercises sustain, several presets, mic positions, felt/tape bodies, HOME and the demo and writes `audio.wav` plus screenshots into `out/`.

## Files

- `firmware/little-piano/main.c` — parameters, pages, FOCUS, state, demo, arpeggiator, MIDI/pedal routing and editor bytes.
- `firmware/little-piano/little_piano_engine.c/.h` — allocation-free DSP engine and public control struct.
- `firmware/little-piano/little_piano_presets.h` — generated 16-preset table (from `tools/make_presets.py`).
- `firmware/little-piano/editor/index.html` — optional custom Editor page.
- `firmware/little-piano/firmware.json`, `icon.png`, `wasmtest.json` — manifest, tile and render script.
- `sdk/` — vendored VIBE FM SDK, Apache-2.0; see `THIRD-PARTY-NOTICES.md`.

## License

Little Piano firmware: Apache-2.0 (see `LICENSE`). Vendored VIBE FM SDK: Apache-2.0, Copyright 2026 Sven Trogus (zvenson); see `sdk/LICENSE` and `sdk/NOTICE`. Built with the VIBE FM SDK.
