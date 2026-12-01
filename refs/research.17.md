For an AI agent working on Windows, use this toolchain:

- **miniaudio** — let the C app render/play audio and write test notes to WAV.
- **Python 3** with **NumPy, SciPy, librosa, SoundFile, and Matplotlib** — load your WAVs, compare them with piano reference recordings, and report differences in pitch, attack, spectrum, and decay.
- **Audacity** — optional, for you to listen to and inspect results.

The agent’s loop is: **edit C code → compile → render WAV → run Python comparison → adjust parameters**. Give it labeled real-piano WAV references for the notes and playing strengths you want to match; without those, it can’t make a meaningful comparison.