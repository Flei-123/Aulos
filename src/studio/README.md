# studio

Offline sound and music making. One entry point, `aul_studio_run(command, json)`
(`api.cpp`), used by `tools/aulos_studio.cpp` and by hosts such as Daidalos.
Never called from the audio thread. Formats: `docs/STUDIO.md`.

- `sampler/` recorded instruments (SFZ subset) and the library scan
- `synth/` the one synthesis core: patches for notes and for sound effects
- `score/` score text to mix and stems
- `sfx/` effect recipes to wav files and bank events
- `check/` measurements that replace ears

Tests: `tests/test_studio_*.cpp`. Not part of the web build.
