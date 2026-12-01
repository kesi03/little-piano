# Third-party notices

## VIBE FM SDK

`little-piano/sdk/` is a vendored copy of the VIBE FM SDK, Copyright 2026 Sven Trogus (zvenson), licensed under the Apache License, Version 2.0. The full license and NOTICE are in `sdk/LICENSE` and `sdk/NOTICE`, and are included in the packaged firmware under `licenses/sdk/`.

`little-piano/tools/check_blocks.mjs` and `little-piano/tools/shim/python3.exe` are build helpers copied from the SDK/mda-vibe workspace for Windows builds.

## Sound and DSP

Little Piano contains **no sample ROMs, impulse responses or third-party sound data**. All sound is generated in `firmware/little-piano/little_piano_engine.c`: three Karplus-Strong-style strings per note, nonlinear hammer excitation, resonator banks, soundboard/cabinet modes, pedal mechanics, microphone EQ, tape, ambience and limiting.

The physical-piano feature list was informed by the mda Piano engine in the sibling `mda-vibe` app, but no mda code or ROM data is copied into Little Piano.

## Artwork

`firmware/little-piano/icon.png` and `docs/card.png` are generated from original geometry by `tools/make_art.py` using Pillow at build/documentation time. Pillow is not shipped with the firmware.
